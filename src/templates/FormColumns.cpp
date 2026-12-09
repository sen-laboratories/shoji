/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "FormColumns.h"

#include <ControlLook.h>
#include <GridLayout.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <SpaceLayoutItem.h>
#include <StringView.h>
#include <TextControl.h>

#include <algorithm>
#include <set>
#include <string.h>

const char* const FormColumns::kListColumn = "list-column";


FormColumns::FormColumns(const char* name)
    :
    BGridView(be_control_look->DefaultItemSpacing() * 2, 0),
    fFields(new BGridView(be_control_look->DefaultItemSpacing(), be_control_look->DefaultLabelSpacing())),
    fRows(0),
    fLists(new BGroupView(B_VERTICAL, be_control_look->DefaultItemSpacing()))
{
    SetName(name);
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetFont(be_plain_font);
    GridLayout()->SetInsets(0, 0, 0, 0);
    fFields->SetName("fields");
    fFields->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    fFields->GridLayout()->SetInsets(0, 0, 0, 0);
    fFields->GridLayout()->SetColumnWeight(0, 0);
    fFields->GridLayout()->SetColumnWeight(1, 1);
    fLists->SetName(kListColumn);
    fLists->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    GridLayout()->AddView(fFields, 0, 0);
    GridLayout()->AddView(fLists, 1, 0);
    GridLayout()->SetColumnWeight(0, 1);
    GridLayout()->SetColumnWeight(1, 1);
}


FormColumns::FormColumns(BMessage* archive)
    :
    BGridView(archive),
    fFields(NULL),
    fRows(0),
    fLists(NULL)
{
}


FormColumns::~FormColumns()
{
}


BArchivable*
FormColumns::Instantiate(BMessage* archive)
{
    if (!validate_instantiation(archive, "FormColumns"))
        return NULL;
    return new FormColumns(archive);
}


BTextControl*
FormColumns::AddField(const char* attribute, const char* label)
{
    BString labelName(attribute);
    labelName << ":label";
    BStringView* labelView = new BStringView(labelName.String(), label);
    labelView->SetAlignment(B_ALIGN_RIGHT);
    labelView->SetExplicitAlignment(BAlignment(B_ALIGN_RIGHT, B_ALIGN_VERTICAL_CENTER));
    BTextControl* field = new BTextControl(attribute, NULL, "", NULL);
    fFields->GridLayout()->AddView(labelView, 0, fRows);
    fFields->GridLayout()->AddView(field, 1, fRows);
    fRows++;
    return field;
}


BTextControl*
FormColumns::AddList(const char* attribute, const char* label)
{
    // the label above the list, close to it; the sections apart from each other
    BGroupView* section = new BGroupView(B_VERTICAL, be_control_look->DefaultLabelSpacing());
    section->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    BString labelName(attribute);
    labelName << ":label";
    BStringView* labelView = new BStringView(labelName.String(), label);
    labelView->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
    BTextControl* field = new BTextControl(attribute, NULL, "", NULL);
    section->GroupLayout()->AddView(labelView, 0);
    section->GroupLayout()->AddView(field, 1);
    fLists->GroupLayout()->AddView(section);
    return field;
}


void
FormColumns::SetMinFieldWidth(float width)
{
    fFields->GridLayout()->SetMinColumnWidth(1, width);
}


/**
 * A column of a grid is no wider than the smallest of the maximum widths in it: one control that does not stretch (a date) would hold every field at its width, and the
 * room that a wider window has is left empty. Such a control gets a view around it that does stretch, and stays at the left of it.
 */
static void
LetFieldsGrow(BView* form)
{
    BGridLayout* grid = form != NULL ? dynamic_cast<BGridLayout*>(form->GetLayout()) : NULL;
    if (grid == NULL)
        return;
    // (for a cell that is covered by what spans both columns, a list, BGridLayout::ItemAt() returns a mark that is no item: only what is among the items is one)
    std::set<BLayoutItem*> items;
    BLayout* layout = grid;
    for (int32 index = 0; index < layout->CountItems(); index++)
        items.insert(layout->ItemAt(index));
    for (int32 row = 0; row < grid->CountRows(); row++) {
        BLayoutItem* item = grid->ItemAt(1, row);
        BView* field = items.count(item) > 0 ? item->View() : NULL;
        if (field == NULL || field->MaxSize().width >= B_SIZE_UNLIMITED || !grid->RemoveView(field))
            continue;
        BGroupView* cell = new BGroupView(B_HORIZONTAL, 0);
        cell->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
        cell->GroupLayout()->AddView(field);
        cell->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
        grid->AddView(cell, 1, row);
    }
}


void
FormColumns::Balance(BView* root)
{
    BView* lists = root != NULL ? root->FindView(kListColumn) : NULL;
    BView* parent = lists != NULL ? lists->Parent() : NULL;
    BGridLayout* grid = parent != NULL ? dynamic_cast<BGridLayout*>(parent->GetLayout()) : NULL;
    BLayoutItem* fieldsItem = grid != NULL ? grid->ItemAt(0, 0) : NULL;
    BView* fields = fieldsItem != NULL ? fieldsItem->View() : NULL;
    if (fields == NULL) {
        LetFieldsGrow(root);    // a form of one column
        return;
    }
    LetFieldsGrow(fields);

    // the fields keep their height (a form does not spread its rows), the lists take the height of the row
    fields->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_TOP));
    lists->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_USE_FULL_HEIGHT));
    lists->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED));

    // equal columns: both start at the width that the wider one asks for, and grow alike
    const float width = std::max(std::max(fields->PreferredSize().Width(), fields->MinSize().Width()),
        std::max(lists->PreferredSize().Width(), lists->MinSize().Width()));
    grid->SetMinColumnWidth(0, width);
    grid->SetMinColumnWidth(1, width);
    grid->SetColumnWeight(0, 1);
    grid->SetColumnWeight(1, 1);
    parent->InvalidateLayout(true);
}


bool
FormColumns::InListColumn(BView* view)
{
    for (BView* parent = view != NULL ? view->Parent() : NULL; parent != NULL; parent = parent->Parent()) {
        if (parent->Name() != NULL && strcmp(parent->Name(), kListColumn) == 0)
            return true;
    }
    return false;
}


void
FormColumns::SetListWeight(BView* list, float weight)
{
    // the item of the column that holds the list (its section, with the label)
    BView* child = list;
    for (BView* parent = list != NULL ? list->Parent() : NULL; parent != NULL; child = parent, parent = parent->Parent()) {
        if (parent->Name() == NULL || strcmp(parent->Name(), kListColumn) != 0)
            continue;
        BGroupLayout* column = dynamic_cast<BGroupLayout*>(parent->GetLayout());
        const int32 index = column != NULL ? column->IndexOfView(child) : -1;
        if (index >= 0 && column->ItemWeight(index) != weight) {
            column->SetItemWeight(index, weight);
            parent->InvalidateLayout();
        }
        return;
    }
}
