/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2024-2026 SEN Labs e.U.
 */

#include <Alert.h>
#include <Control.h>
#include <GridLayout.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <SpaceLayoutItem.h>
#include <TextView.h>
#include <math.h>
#include <StringView.h>
#include <algorithm>
#include <map>
#include <vector>
#include <Layout.h>
#include <TextControl.h>
#include <Directory.h>
#include <Entry.h>
#include <Errors.h>
#include <File.h>
#include <FindDirectory.h>
#include <Path.h>
#include <cstdio>
#include <cstring>

#include "ShojiTemplateView.h"
#include "ShojiLinkLabel.h"
#include "ShojiDuration.h"
#include <sen/SenTimeAttributes.h>

#include "ShojiDateControl.h"
#include "ShojiDateTimeControl.h"
#include "ShojiDurationControl.h"
#include "ShojiListControl.h"
#include "../templates/FormColumns.h"
#include "../templates/ShojiTemplateOptions.h"
#include "../templates/entity/x-vnd.sen-labs.entity.place/PlaceMapView.h"

/*
 * custom MIME-specific template view for the provided source file type.
 * Builds a view from an archived view serving as a template and populates view controls
 * named after source file attributes according to type and attribute value.
 */
ShojiTemplateView::ShojiTemplateView(const char* mimeType) : ShojiView()
{
    fMimeType = mimeType;
    fType = fMimeType.String();
}

ShojiTemplateView::~ShojiTemplateView()
{
}

const char* ShojiTemplateView::GetType() {
    return fType;
}

status_t ShojiTemplateView::Initialize() {
    return LookupView(fType);
}

// The folders that may hold templates, in the order of the search: the user's own settings first (they replace a template
// that a package brings), then the data folders of the user and of the system (where packages put `data/shoji/templates`).
static const directory_which kTemplateFolders[] = {
    B_USER_SETTINGS_DIRECTORY,
    B_USER_DATA_DIRECTORY,
    B_USER_NONPACKAGED_DATA_DIRECTORY,
    B_SYSTEM_DATA_DIRECTORY,
    B_SYSTEM_NONPACKAGED_DATA_DIRECTORY,
};

status_t ShojiTemplateView::FindTemplateFile(const char* mimeType, BPath* file)
{
    // a MIME type names a folder: nothing that leaves the folder of the templates
    if (mimeType == NULL || mimeType[0] == '\0' || strstr(mimeType, "..") != NULL || mimeType[0] == '/')
        return B_BAD_VALUE;

    for (directory_which which : kTemplateFolders) {
        BPath path;
        if (find_directory(which, &path) != B_OK
                || path.Append(SHOJI_TEMPLATE_PATH) != B_OK
                || path.Append(mimeType) != B_OK
                || path.Append(SHOJI_TEMPLATE_NAME) != B_OK)
            continue;

        BEntry entry(path.Path(), true);
        if (entry.Exists() && entry.IsFile()) {
            *file = path;
            return B_OK;
        }
    }
    return B_ENTRY_NOT_FOUND;
}

status_t ShojiTemplateView::LookupView(const char* mimeType) {
    BPath path;
    status_t status = FindTemplateFile(mimeType, &path);
    if (status != B_OK) {
        printf("no view template defined for MIME type %s.\n", mimeType);
        return status;
    }

    // the view template is an archived view, in the folder of the MIME type
    // (this folder will contain other assets later, like DataProviders)
    BFile templateFile(path.Path(), B_READ_ONLY);
    if ((status = templateFile.InitCheck()) != B_OK) {
        printf("error reading template file %s: %s\n", path.Path(), strerror(status));
        return status;
    }
    BMessage archivedViewMsg;
    status = archivedViewMsg.Unflatten(&templateFile);
    if (status != B_OK) {
        printf("error unwrapping template view %s: %s\n", path.Path(), strerror(status));
        return status;
    }

    // (a template of someone else may say anything: kept in what a window can show)
    fPictureScale = std::min(std::max(archivedViewMsg.GetFloat(SHOJI_FIELD_PICTURE_SCALE, 1), 0.5f), 4.0f);

    fEditsText = archivedViewMsg.GetBool(SHOJI_FIELD_TEXT, false);
    for (const char* name : {SHOJI_FIELD_NOTE_HELPER, SHOJI_FIELD_PICK_DAY, SHOJI_FIELD_ROW_MOVE, SHOJI_FIELD_ROW_WITH}) {
        const char* value;
        for (int32 i = 0; archivedViewMsg.FindString(name, i, &value) == B_OK; i++)
            fOptions.AddString(name, value);
    }
    fBindings.MakeEmpty();
    BMessage bound;
    for (int32 i = 0; archivedViewMsg.FindMessage(SHOJI_FIELD_ON_COMMIT, i, &bound) == B_OK; i++)
        fBindings.AddMessage(SHOJI_FIELD_ON_COMMIT, &bound);

    fView = new BView(&archivedViewMsg);
    printf("template %s unwrapped, view is %s\n", path.Path(), (fView == NULL ? "NULL" : "SET"));

    return (fView != NULL ? B_OK : B_ERROR);
}

// What a form of a grid (FormView: labels in the first column, the fields in the second) looks like before anything is replaced in it. A cell of a grid
// is not looked up once a control spans both columns (ItemAt() of such a cell returns what is not an item), so the rows are read once, first.
struct FormRows {
    std::map<BView*, int32> rowOfField;     // the control of the second column and its row
    std::vector<BView*>     labels;         // the view of the first column, by row (NULL if there is none)
    float                   labelWidth;     // as wide as the widest label
};

static void ReadFormRows(BGridLayout* grid, FormRows* rows)
{
    rows->labelWidth = 0;
    rows->labels.assign(grid->CountRows(), NULL);
    for (int32 r = 0; r < grid->CountRows(); r++) {
        BLayoutItem* label = grid->ItemAt(0, r);
        if (label != NULL && label->View() != NULL) {
            rows->labels[r] = label->View();
            rows->labelWidth = std::max(rows->labelWidth, label->View()->PreferredSize().Width());
        }
        BLayoutItem* field = grid->ItemAt(1, r);
        if (field != NULL && field->View() != NULL)
            rows->rowOfField[field->View()] = r;
    }
}

// A template made for text fields shows a list attribute in one: its field is replaced by the control for lists, in the place of the field
// (a template that has the control for lists itself is left alone). The control keeps the label and the width of the label of the field.
static BView* UpgradeToList(BView* view, const ShojiAttribute& attr, std::map<BGridLayout*, FormRows>& forms)
{
    BTextControl* field = dynamic_cast<BTextControl*>(view);
    BView* parent = view->Parent();
    BLayout* layout = parent != NULL ? parent->GetLayout() : NULL;
    if (field == NULL || layout == NULL || attr.type != B_STRING_TYPE)
        return view;

    // in a form of a grid (FormView) the label stands in the first column, right-aligned: the list control takes it over and spans both columns, so that the label is
    // in the middle of the height of the list alone (the field and the buttons below the list are not part of it); it has the width of the column as it was
    BGridLayout* grid = dynamic_cast<BGridLayout*>(layout);
    int32 row = -1;
    BView* labelView = NULL;
    BString labelText;
    float labelWidth = 0;
    if (grid != NULL) {
        if (forms.find(grid) == forms.end())
            ReadFormRows(grid, &forms[grid]);
        const FormRows& rows = forms[grid];
        auto found = rows.rowOfField.find(view);
        if (found == rows.rowOfField.end())
            return view;
        row = found->second;
        labelView = row < (int32) rows.labels.size() ? rows.labels[row] : NULL;
        labelWidth = rows.labelWidth;
        if (BStringView* text = dynamic_cast<BStringView*>(labelView))
            labelText = text->Text();
    }

    ShojiListControl* list = grid != NULL
        ? new ShojiListControl(attr.name.String(), attr.list.separator, labelText.String(), labelWidth, B_ALIGN_RIGHT)
        : new ShojiListControl(attr.name.String(), attr.list.separator, field->Label(), field->Divider());
    if (grid != NULL) {
        if (!grid->RemoveView(field) || (labelView != NULL && !grid->RemoveView(labelView))) {
            delete list;
            return view;
        }
        grid->AddView(list, 0, row, 2, 1);
        delete labelView;
        forms[grid].labels[row] = NULL;
    } else {
        int32 index = layout->IndexOfView(field);
        if (index < 0 || !layout->RemoveView(field)) {
            delete list;
            return view;
        }
        layout->AddView(index, list);
        // (a list in the column of lists fills its share of the height)
        if (FormColumns::InListColumn(list))
            list->SetFillsHeight(true);
    }
    delete field;
    return list;
}

// A duration (an ISO 8601 text such as PT2H) is shown and typed as a clock time: the field is replaced, in its place, by the control for durations (as the generated forms do). The label
// stays where it is, in the first column; a template that has the control itself is left alone.
static BView* UpgradeToDuration(BView* view, const ShojiAttribute& attr, std::map<BGridLayout*, FormRows>& forms)
{
    BTextControl* field = dynamic_cast<BTextControl*>(view);
    BView* parent = view->Parent();
    BGridLayout* grid = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
    if (field == NULL || grid == NULL || attr.type != B_STRING_TYPE || !shoji::IsDurationAttribute(attr.name.String()) || dynamic_cast<ShojiDurationControl*>(view) != NULL)
        return view;
    if (forms.find(grid) == forms.end())
        ReadFormRows(grid, &forms[grid]);
    auto found = forms[grid].rowOfField.find(view);
    if (found == forms[grid].rowOfField.end())
        return view;
    const int32 row = found->second;

    ShojiDurationControl* duration = new ShojiDurationControl(attr.name.String(), "");
    if (!grid->RemoveView(field)) {
        delete duration;
        return view;
    }
    grid->AddView(duration, 1, row);
    forms[grid].rowOfField.erase(view);
    forms[grid].rowOfField[duration] = row;
    delete field;
    return duration;
}

// A day (a birthday, a publication date: a value of type time at midnight UTC) is picked with the date control of the Time preferences, as in the generated forms: the field is replaced, in its
// place, by the control. A field with no day yet (or a time of day) stays a text field, where a day is typed (2026-05-16); the times that the temporal engine reads (the start of an event,
// with its fuzzy forms) are text as well. A template that has the control itself is left alone.
static BView* UpgradeToDate(BView* view, const ShojiAttribute& attr, const char* text, std::map<BGridLayout*, FormRows>& forms, bool picked)
{
    BTextControl* field = dynamic_cast<BTextControl*>(view);
    BView* parent = view->Parent();
    BGridLayout* grid = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
    // (a day that may be missing, the birthday, has the control with no date in it)
    const bool empty = text[0] == '\0' && (ShojiDateControl::IsDayAttribute(attr.name.String()) || picked);
    // the start and the end of something (an event) are a day or a time of day: the control for both. What is no day or time (a fuzzy value: 1994-05~, 202X) stays a text field
    if (field != NULL && grid != NULL && attr.type == B_TIME_TYPE && sen::timeattr::Find(attr.name.String()) != NULL
            && (text[0] == '\0' || ShojiDateTimeControl::IsDateTimeText(text))) {
        if (forms.find(grid) == forms.end())
            ReadFormRows(grid, &forms[grid]);
        auto row = forms[grid].rowOfField.find(view);
        if (row == forms[grid].rowOfField.end())
            return view;
        const int32 rowIndex = row->second;
        ShojiDateTimeControl* dateTime = new ShojiDateTimeControl(attr.name.String());
        dateTime->SetDateTimeText(text);
        dateTime->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
        if (!grid->RemoveView(field)) {
            delete dateTime;
            return view;
        }
        grid->AddView(dateTime, 1, rowIndex);
        forms[grid].rowOfField.erase(view);
        forms[grid].rowOfField[dateTime] = rowIndex;
        delete field;
        return dateTime;
    }
    if (field == NULL || grid == NULL || attr.type != B_TIME_TYPE || !(ShojiDateControl::IsDateText(text) || empty) || sen::timeattr::Find(attr.name.String()) != NULL)
        return view;
    if (forms.find(grid) == forms.end())
        ReadFormRows(grid, &forms[grid]);
    auto found = forms[grid].rowOfField.find(view);
    if (found == forms[grid].rowOfField.end())
        return view;
    const int32 row = found->second;

    ShojiDateControl* date = new ShojiDateControl(attr.name.String());
    if (empty) {
        date->SetUnsettable(true);
        date->SetUnset();
    } else {
        date->SetUnsettable(ShojiDateControl::IsDayAttribute(attr.name.String()) || picked);
        date->SetDateText(text);
    }
    // (as in the generated form: as wide as it needs, next to the label)
    date->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
    if (!grid->RemoveView(field)) {
        delete date;
        return view;
    }
    grid->AddView(date, 1, row);
    forms[grid].rowOfField.erase(view);
    forms[grid].rowOfField[date] = row;
    delete field;
    return date;
}

// The label of a field that links somewhere (the homepage, the location) is a link: the label view of the first column is replaced, in its place, by one that is shown and
// acts as a link while the field has a text (see ShojiLinkLabel). A template that has a label of another kind is left alone.
static void UpgradeToLink(BView* view, const ShojiAttribute& attr, const char* mimeType, std::map<BGridLayout*, FormRows>& forms)
{
    if (shoji::LinkKindOf(attr.name.String(), mimeType) == shoji::kNoLink)
        return;
    BView* parent = view->Parent();
    BGridLayout* grid = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
    if (grid == NULL)
        return;
    if (forms.find(grid) == forms.end())
        ReadFormRows(grid, &forms[grid]);
    FormRows& rows = forms[grid];
    auto found = rows.rowOfField.find(view);
    if (found == rows.rowOfField.end() || found->second >= (int32) rows.labels.size())
        return;
    const int32 row = found->second;
    BStringView* label = dynamic_cast<BStringView*>(rows.labels[row]);
    if (label == NULL)
        return;
    ShojiLinkLabel* link = new ShojiLinkLabel(attr.name.String(), label->Text());
    if (!grid->RemoveView(label)) {
        delete link;
        return;
    }
    grid->AddView(link, 0, row);
    delete label;
    rows.labels[row] = link;
}

// The label of a field: in a grid form the view of the first column of its row (a link label too), else the view named <attribute>:label (the label above a list).
static BView* LabelOf(BView* view, const ShojiAttribute& attr, std::map<BGridLayout*, FormRows>& forms)
{
    BView* parent = view->Parent();
    BGridLayout* grid = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
    if (grid != NULL && forms.find(grid) != forms.end()) {
        const FormRows& rows = forms[grid];
        auto found = rows.rowOfField.find(view);
        if (found != rows.rowOfField.end() && found->second < (int32) rows.labels.size())
            return rows.labels[found->second];
    }
    BString name(attr.name);
    name << ":label";
    BView* root = view;
    while (root->Parent() != NULL)
        root = root->Parent();
    return root->FindView(name.String());
}

// The date control of a row gets a button that drops down a calendar: both stand in the cell of the date.
static void AddDayPicker(BView* view, std::map<BGridLayout*, FormRows>& forms)
{
    ShojiDateControl* date = dynamic_cast<ShojiDateControl*>(view);
    BView* parent = date != NULL ? date->Parent() : NULL;
    BGridLayout* grid = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
    if (grid == NULL || forms.find(grid) == forms.end())
        return;
    auto found = forms[grid].rowOfField.find(view);
    if (found == forms[grid].rowOfField.end())
        return;
    const int32 row = found->second;
    if (!grid->RemoveView(date))
        return;
    ShojiDayPicker* picker = new ShojiDayPicker(date);
    picker->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
    grid->AddView(picker, 1, row);
    forms[grid].rowOfField.erase(view);
    forms[grid].rowOfField[picker] = row;
}

// The field of one row (with its label) goes to the end of the row of another; its row stays, empty (a template puts it last).
static void MoveToRow(BView* moved, BView* with, std::map<BGridLayout*, FormRows>& forms)
{
    BTextControl* field = dynamic_cast<BTextControl*>(moved);
    BView* parent = field != NULL ? field->Parent() : NULL;
    BGridLayout* grid = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
    if (grid == NULL || with == NULL || forms.find(grid) == forms.end())
        return;
    // (the view in the cell of the grid: the control itself, or what it stands in)
    BView* cell = with;
    while (cell != NULL && cell->Parent() != parent)
        cell = cell->Parent();
    FormRows& rows = forms[grid];
    auto from = rows.rowOfField.find(moved);
    auto to = rows.rowOfField.find(cell);
    if (from == rows.rowOfField.end() || to == rows.rowOfField.end() || from->second >= (int32) rows.labels.size())
        return;
    BView* label = rows.labels[from->second];
    const int32 row = to->second;
    if (!grid->RemoveView(cell) || !grid->RemoveView(field) || (label != NULL && !grid->RemoveView(label)))
        return;

    BGroupView* line = new BGroupView(B_HORIZONTAL, B_USE_DEFAULT_SPACING);
    line->GroupLayout()->SetInsets(0, 0, 0, 0);
    line->GroupLayout()->AddView(cell);
    line->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
    if (label != NULL)
        line->GroupLayout()->AddView(label);
    line->GroupLayout()->AddView(field);
    const float width = ceilf(be_plain_font->StringWidth("reflection") + be_plain_font->Size() * 3);
    field->TextView()->SetExplicitMinSize(BSize(width, B_SIZE_UNSET));
    field->SetExplicitMaxSize(BSize(width + 8, B_SIZE_UNSET));
    line->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
    grid->AddView(line, 1, row);
    rows.labels[from->second] = NULL;
    rows.rowOfField.erase(moved);
    rows.rowOfField.erase(cell);
    rows.rowOfField[line] = row;
}

// controls are named after the attributes they show, the others of the template are left alone.
status_t ShojiTemplateView::Populate(const ShojiAttributeList& attrs, const BMessage* values)
{
    std::map<BGridLayout*, FormRows> forms;
    for (const ShojiAttribute& attr : attrs) {
        BView* view = fView->FindView(attr.name.String());
        if (view == NULL)
            continue;
        BString text;
        values->FindString(attr.name.String(), &text);
        if (attr.list.isList) {
            view = UpgradeToList(view, attr, forms);
        } else {
            view = UpgradeToDuration(view, attr, forms);
            bool picked = false;
            const char* asked;
            for (int32 i = 0; fOptions.FindString(SHOJI_FIELD_PICK_DAY, i, &asked) == B_OK; i++)
                picked = picked || attr.name == asked;
            view = UpgradeToDate(view, attr, text.String(), forms, picked);
        }
        if (!attr.list.isList)
            UpgradeToLink(view, attr, fMimeType.String(), forms);
        // what the attribute is (its description in the ontology): the help of the field and of its label
        shoji::SetFieldHelp(view, attr.description.String());
        shoji::SetFieldHelp(LabelOf(view, attr, forms), attr.description.String());
        if (!shoji::SetControlValue(view, text.String()))
            continue;

        if (BControl* control = dynamic_cast<BControl*>(view))
            shoji::SetControlEditable(control, attr.editable);
    }

    // what the template asks of the rows: a calendar beside a date, and a short field at the end of the row of another
    const char* asked;
    for (int32 i = 0; fOptions.FindString(SHOJI_FIELD_PICK_DAY, i, &asked) == B_OK; i++)
        AddDayPicker(fView->FindView(asked), forms);
    if (fOptions.HasString(SHOJI_FIELD_ROW_MOVE))
        MoveToRow(fView->FindView(fOptions.GetString(SHOJI_FIELD_ROW_MOVE, "")), fView->FindView(fOptions.GetString(SHOJI_FIELD_ROW_WITH, "")), forms);

    // the start and the end of something stand in two rows: one box All day for both, in the middle between them (a form that has only one of them has the box beside it)
    {
        ShojiDateTimeControl* controls[2] = {
            dynamic_cast<ShojiDateTimeControl*>(fView->FindView("schema:startDate")),
            dynamic_cast<ShojiDateTimeControl*>(fView->FindView("schema:endDate"))
        };
        int32 rows[2] = {-1, -1};
        BView* labels[2] = {NULL, NULL};
        BGridLayout* grid = NULL;
        for (int i = 0; i < 2; i++) {
            BView* parent = controls[i] != NULL ? controls[i]->Parent() : NULL;
            BGridLayout* own = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
            if (own == NULL || forms.find(own) == forms.end() || forms[own].rowOfField.find(controls[i]) == forms[own].rowOfField.end()) {
                controls[i] = NULL;
                continue;
            }
            grid = own;
            rows[i] = forms[own].rowOfField[controls[i]];
            labels[i] = rows[i] < (int32) forms[own].labels.size() ? forms[own].labels[rows[i]] : NULL;
        }
        if (controls[0] != NULL && controls[1] != NULL && ShojiCombineAllDay(grid, controls[0], rows[0], labels[0], controls[1], rows[1], labels[1]))
            ;
        else {
            for (int i = 0; i < 2; i++) {
                if (controls[i] != NULL)
                    ShojiAddAllDay(grid, controls[i], rows[i]);
            }
        }
    }

    // the map of a place (the template of a place has one) shows where it is
    if (PlaceMapView* map = dynamic_cast<PlaceMapView*>(fView->FindView(PlaceMapView::ViewName())))
        map->SetPlace(values);

    // a form of two columns: equally wide, the lists as high as the fields
    FormColumns::Balance(fView);

    return B_OK;
}
