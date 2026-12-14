/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */

#include "ShojiMessageView.h"

#include <Alert.h>
#include <Alignment.h>
#include <Bitmap.h>
#include <Box.h>
#include <Button.h>
#include <ControlLook.h>
#include <Mime.h>
#include <CheckBox.h>
#include <GridLayout.h>
#include <DecimalSpinner.h>
#include <File.h>
#include <FindDirectory.h>
#include <GridView.h>
#include <IconUtils.h>
#include <LayoutItem.h>
#include <ListItem.h>
#include <Menu.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <OutlineListView.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <RadioButton.h>
#include <Resources.h>
#include <Screen.h>
#include <ScrollBar.h>
#include <ScrollView.h>
#include <Slider.h>
#include <SpaceLayoutItem.h>
#include <Spinner.h>
#include <Url.h>
#include <SplitView.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>
#include <ToolTip.h>
#include <Window.h>

#include <sen/SenFilterMenu.h>

#include <algorithm>
#include <math.h>
#include <set>
#include <stdio.h>
#include <string.h>

#include <sen/SenList.h>
#include <sen/SenMessagePath.h>
#include <sen/SenSettingsForm.h>

#include "../app/ShojiDateControl.h"
#include "../app/ShojiFontControl.h"
#include "../app/ShojiFormScroller.h"
#include "../app/ShojiListControl.h"
#include "../app/ShojiPreviewWindow.h"
#include "../app/ShojiStateIcon.h"
#include "../app/ShojiTableControl.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiMessageView"


using namespace sen::settings;
namespace form = sen::settings::form;

namespace {

/** A view that draws a bitmap (the icon of a status line). */
class IconView : public BView {
public:
    IconView(BBitmap* icon)
        :
        BView("sen:status icon", B_WILL_DRAW),
        fIcon(icon)
    {
        SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
        SetDrawingMode(B_OP_ALPHA);
        SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
        const BSize size = fIcon->Bounds().Size();
        SetExplicitMinSize(BSize(size.width + 1, size.height + 1));
        SetExplicitMaxSize(BSize(size.width + 1, size.height + 1));
        SetExplicitPreferredSize(BSize(size.width + 1, size.height + 1));
    }
    ~IconView() { delete fIcon; }
    virtual void Draw(BRect) { DrawBitmap(fIcon, BPoint(0, 0)); }

private:
    BBitmap*    fIcon;
};

// what the controls tell the view (it is their target)
enum {
    kMsgText    = 'MVtx',       // a text field was kept (Enter, or the field was left): path
    kMsgBool    = 'MVbo',       // a check box: path
    kMsgChoice  = 'MVch',       // an item of a menu: path, value
    kMsgList    = 'MVls',       // a list changed: node, name
    kMsgNumber  = 'MVnu',       // a spinner or a slider: path
    kMsgDate    = 'MVda',       // a date: path
    kMsgSelect  = 'MVse',       // a node of the tree was selected
    kMsgTable   = 'MVtb',       // a cell of a table was changed: path, value
    kMsgPopup   = 'MVpu',       // a value was picked from the list that follows a text field: path, value
    kMsgInvoke  = 'MViv',       // a row of a table was double-clicked: table, row
    kMsgRow     = 'MVrw',       // another row of a table was selected: table
    kMsgAction  = 'MVac',       // a button (kind `button`) was pressed: path
    kMsgPreview = 'MVpv',       // a button of kind `preview` was pressed: path
    kMsgTyping  = 'MVty'        // the text of a secret field changed (not kept yet): what depends on it is enabled or not
};

// the values of a list are written in one string for the list control, separated by this (a value that contains it is quoted)
const char kListSeparator = ';';

// a node of the tree: the path of the nested message in the working copy
class NodeItem : public BStringItem {
public:
    NodeItem(const char* label, const std::string& path, uint32 level)
        :
        BStringItem(label, level, true),
        fPath(path)
    {
    }

    const std::string& Path() const { return fPath; }

private:
    std::string fPath;
};


// A slider for a number: the positions of the track are the steps from the smallest value, and the value is shown above the thumb.
class ValueSlider : public BSlider {
public:
    ValueSlider(const char* name, BMessage* message, double minimum, double step, int32 positions, int32 decimals)
        :
        BSlider(name, NULL, message, 0, positions, B_HORIZONTAL),
        fMinimum(minimum),
        fStep(step),
        fDecimals(decimals)
    {
    }

    double ValueNumber() const { return fMinimum + Value() * fStep; }

    std::string ValueText() const
    {
        char text[64];
        snprintf(text, sizeof(text), "%.*f", (int)fDecimals, ValueNumber());
        return text;
    }

    void SetNumber(double number) { SetValue((int32)floor((number - fMinimum) / fStep + 0.5)); }

    /** The text that the schema gives for the ends of the track (`min_label`, `max_label`): shown instead of the number when the thumb is at that end. */
    void SetEndTexts(const char* atMinimum, const char* atMaximum)
    {
        fAtMinimum = atMinimum != NULL ? atMinimum : "";
        fAtMaximum = atMaximum != NULL ? atMaximum : "";
    }

    virtual const char* UpdateText() const
    {
        int32 lowest = 0, highest = 0;
        GetLimits(&lowest, &highest);
        if (Value() <= lowest && !fAtMinimum.empty())
            fText = fAtMinimum;
        else if (Value() >= highest && !fAtMaximum.empty())
            fText = fAtMaximum;
        else
            fText = ValueText();
        return fText.c_str();
    }

private:
    std::string         fAtMinimum;
    std::string         fAtMaximum;
    double              fMinimum;
    double              fStep;
    int32               fDecimals;
    mutable std::string fText;
};


bool IsIntegerType(type_code type)
{
    switch (type) {
        case B_INT8_TYPE: case B_INT16_TYPE: case B_INT32_TYPE: case B_INT64_TYPE:
        case B_UINT8_TYPE: case B_UINT16_TYPE: case B_UINT32_TYPE: case B_UINT64_TYPE:
            return true;
    }
    return false;
}


bool IsNumberType(type_code type)
{
    return IsIntegerType(type) || type == B_FLOAT_TYPE || type == B_DOUBLE_TYPE;
}


// the decimals that a step needs (0.25 needs two)
int32 DecimalsOf(double step)
{
    int32 decimals = 0;
    while (decimals < 6 && fabs(step * pow(10.0, decimals) - floor(step * pow(10.0, decimals) + 0.5)) > 1e-9)
        decimals++;
    return decimals;
}

// `max_authors` is shown as `Max authors`
std::string Humanize(const std::string& name)
{
    std::string label;
    for (char c : name)
        label += (c == '_' || c == '.') ? ' ' : c;
    if (!label.empty() && label[0] >= 'a' && label[0] <= 'z')
        label[0] = (char)(label[0] - 'a' + 'A');
    return label;
}


const char* TypeName(type_code type)
{
    switch (type) {
        case B_RGB_COLOR_TYPE:      return "color";
        case B_POINT_TYPE:          return "point";
        case B_RECT_TYPE:           return "rectangle";
        case B_REF_TYPE:            return "file reference";
        case B_RAW_TYPE:            return "raw data";
        case B_MESSENGER_TYPE:      return "messenger";
        case B_POINTER_TYPE:        return "pointer";
        case B_SIZE_TYPE:           return "size";
        case B_TIME_TYPE:           return "time";
    }
    return "data of another type";
}


// the node of a message that a path names; the empty path is the message itself
bool NodeIn(const BMessage& root, const std::string& path, BMessage* node)
{
    if (path.empty()) {
        *node = root;
        return true;
    }
    detail::Located located;
    if (detail::Locate(root, path, &located) != B_OK || located.type != B_MESSAGE_TYPE
            || located.step.index >= located.step.count)
        return false;
    return located.container.FindMessage(located.step.name.c_str(), (int32)located.step.index, node) == B_OK;
}


// whether the schema of a field makes a table of it (`kind = table`: the rows are an array of messages; `kind = properties`: the rows are the fields of a message)
bool IsTableKind(const BMessage& attributes, std::string* kind = NULL)
{
    const char* text = NULL;
    if (attributes.FindString(form::kAttrKind, &text) != B_OK || text == NULL)
        return false;
    if (strcmp(text, form::kKindTable) != 0 && strcmp(text, form::kKindProperties) != 0)
        return false;
    if (kind != NULL)
        *kind = text;
    return true;
}


/**
 * The page of the form, scrolled when it is taller than a good part of the screen: a page that fits makes the window as large as it needs (as without this view), a longer one gets
 * a scroll bar instead of a window that reaches below the screen. While there is nothing to scroll there is no scroll bar (see ShojiFormScroller).
 */
class PageScroller : public ShojiFormScroller {
public:
    PageScroller(BView* page)
        :
        ShojiFormScroller(page),
        fPage(page)
    {
        SetName("sen:scroller");
        // (a page that grows while the window keeps its size is told through DoLayout)
        SetFlags(Flags() | B_SUPPORTS_LAYOUT);
    }

    virtual BSize MinSize()
    {
        BSize size = fPage->MinSize();
        BScreen screen(Window());
        size.height = std::min(size.height, floorf(screen.Frame().Height() * 0.65f));
        return size;
    }

    virtual BSize PreferredSize()
    {
        const BSize min = MinSize();
        const BSize preferred = fPage->PreferredSize();
        return BSize(std::max(preferred.width, min.width), min.height);
    }

    virtual BSize MaxSize() { return BSize(B_SIZE_UNLIMITED, B_SIZE_UNLIMITED); }

    virtual void DoLayout() { Update(); }

private:
    BView*  fPage;
};


// whether a condition of `enabled_when` holds for the fields of a message: `key=value` (or `key!=value`), several of them with `&` (all hold) and alternatives with `|` (one holds)
bool ConditionHolds(const std::string& condition, const BMessage& message)
{
    for (size_t from = 0; from <= condition.size(); ) {
        size_t end = condition.find('|', from);
        if (end == std::string::npos)
            end = condition.size();
        const std::string alternative = condition.substr(from, end - from);
        from = end + 1;

        bool all = !alternative.empty();
        for (size_t start = 0; start <= alternative.size() && all; ) {
            size_t stop = alternative.find('&', start);
            if (stop == std::string::npos)
                stop = alternative.size();
            const std::string term = alternative.substr(start, stop - start);
            start = stop + 1;
            const size_t equals = term.find('=');
            // (`key!=value`: the field has another value)
            const bool negated = equals != std::string::npos && equals > 0 && term[equals - 1] == '!';
            std::string have;
            all = equals != std::string::npos
                && GetText(message, EscapeSegment(term.substr(0, negated ? equals - 1 : equals)), &have) == B_OK && (have == term.substr(equals + 1)) != negated;
        }
        if (all)
            return true;
    }
    return false;
}


// whether a path is a cell of the table at `table` (`programs_02.level` of `programs`, `nested.mode` of `nested`)
bool InTable(const std::string& path, const std::string& table)
{
    return path.compare(0, table.size(), table) == 0
        && (path.size() == table.size() || path[table.size()] == '_' || path[table.size()] == '.');
}


// the controls send to the view, which can only be their target when it is in a window
void Connect(BView* parent, BHandler* target)
{
    for (int32 i = 0; i < parent->CountChildren(); i++) {
        BView* child = parent->ChildAt(i);
        if (ShojiListControl* list = dynamic_cast<ShojiListControl*>(child)) {
            list->SetTarget(target);
            continue;
        }
        if (ShojiTableControl* table = dynamic_cast<ShojiTableControl*>(child)) {
            table->SetTarget(target);
            continue;
        }
        // (its menus are its own: it tells what was chosen)
        if (ShojiFontControl* font = dynamic_cast<ShojiFontControl*>(child)) {
            font->SetTarget(target);
            continue;
        }
        if (BMenuField* menuField = dynamic_cast<BMenuField*>(child)) {
            if (menuField->Menu() != NULL)
                menuField->Menu()->SetTargetForItems(target);
        } else if (BControl* control = dynamic_cast<BControl*>(child)) {
            if (control->Message() != NULL)
                control->SetTarget(target);
        }
        Connect(child, target);
    }
}

}   // namespace


// the icon of a type before the label of a button whose schema names one (`icon`)
static void SetIconOfType(BButton* button, const BMessage& attributes)
{
    const char* type = NULL;
    if (attributes.FindString(form::kAttrIcon, &type) != B_OK)
        return;
    BBitmap icon(BRect(BPoint(0, 0), be_control_look->ComposeIconSize(B_MINI_ICON)), B_RGBA32);
    if (BMimeType(type).GetIcon(&icon, (icon_size)(icon.Bounds().IntegerWidth() + 1)) == B_OK)
        button->SetIcon(&icon);
}


/** A text over several lines (`kind = note`), broken at the words to a width that reads well; with room for `rows` lines at least, so that a text that changes does not move the form. */
class ShojiNoteView : public BGroupView {
public:
    ShojiNoteView(const char* name, int32 rows)
        :
        BGroupView(name, B_VERTICAL, 0),
        fRows(rows)
    {
        GroupLayout()->SetInsets(0, 0, 0, 0);
        SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
    }

    void SetText(const std::string& text)
    {
        const float width = be_plain_font->StringWidth("M") * 40;
        std::vector<std::string> lines(1);
        for (size_t from = 0; from < text.size();) {
            size_t to = text.find_first_of(" \n", from);
            if (to == std::string::npos)
                to = text.size();
            const std::string word = text.substr(from, to - from);
            const std::string longer = lines.back().empty() ? word : lines.back() + " " + word;
            if (!lines.back().empty() && be_plain_font->StringWidth(longer.c_str()) > width)
                lines.push_back(word);
            else
                lines.back() = longer;
            if (to < text.size() && text[to] == '\n')
                lines.push_back(std::string());
            from = to + 1;
        }
        lines.resize(std::max(lines.size(), (size_t)fRows), std::string());

        while (BView* old = ChildAt(0)) {
            old->RemoveSelf();
            delete old;
        }
        for (const std::string& line : lines) {
            BStringView* shown = new BStringView("sen:note", line.empty() ? " " : line.c_str());
            shown->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
            GroupLayout()->AddView(shown);
        }
    }

private:
    int32   fRows;
};


// The one handler of a form that the masters (`update_msg`) tell their updates: a master sends them as notices (BHandler::SendNotices) to its observers, the form is the observer of each,
// and passes the notice on to the details that listen to its command.
class ShojiChangeHandler : public BHandler {
public:
    ShojiChangeHandler(ShojiMessageView* form)
        :
        BHandler("sen:changes"),
        fForm(form)
    {
    }

    virtual void MessageReceived(BMessage* message)
    {
        if (message->what == B_OBSERVER_NOTICE_CHANGE)
            fForm->_ApplyNotice(*message);
        else
            BHandler::MessageReceived(message);
    }

private:
    ShojiMessageView*   fForm;
};


ShojiMessageView::ShojiMessageView(const char* name)
    :
    BGroupView(name, B_VERTICAL, 0),
    fEditable(true),
    fRootLabel("Settings"),
    fSplit(NULL),
    fTreeScroll(NULL),
    fTree(NULL),
    fPaneHolder(NULL),
    fPane(NULL)
{
    fChange = new ShojiChangeHandler(this);
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);

    fTree = new BOutlineListView("sen:tree", B_SINGLE_SELECTION_LIST);
    fTree->SetSelectionMessage(new BMessage(kMsgSelect));
    fTreeScroll = new BScrollView("sen:tree scroll", fTree, 0, false, true, B_FANCY_BORDER);
    fTreeScroll->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 12, B_SIZE_UNSET));
    fTreeScroll->SetExplicitPreferredSize(BSize(be_plain_font->StringWidth("M") * 16, B_SIZE_UNSET));
    fTreeScroll->Hide();

    fPaneHolder = new BGroupView("sen:pane", B_VERTICAL, 0);
    fPaneHolder->GroupLayout()->SetInsets(B_USE_DEFAULT_SPACING);

    fSplit = new BSplitView(B_HORIZONTAL, 0);
    fSplit->AddChild(fTreeScroll, 0.25f);
    PageScroller* scroller = new PageScroller(fPaneHolder);
    BGroupView* page = new BGroupView("sen:page scroll", B_HORIZONTAL, 0);
    page->GroupLayout()->AddView(scroller);
    page->GroupLayout()->AddView(scroller->BarColumn());
    fSplit->AddChild(page, 0.75f);
    GroupLayout()->AddView(fSplit);

    fPane = new BGridView("sen:empty");
    fPaneHolder->GroupLayout()->AddView(fPane);
}


// The form is made from data, so it archives as a stub: what is needed to load the class (see SenSettingsFormHost.h).
BArchivable* ShojiMessageView::Instantiate(BMessage* archive)
{
    if (!validate_instantiation(archive, form::kViewClass))
        return NULL;
    return new ShojiMessageView(archive->GetString("_name", "message view"));
}


status_t ShojiMessageView::Archive(BMessage* archive, bool deep) const
{
    status_t result = BArchivable::Archive(archive, false);
    if (result == B_OK) {
        archive->RemoveName("add_on");
        result = archive->AddString("add_on", form::kShojiSignature);
    }
    if (result == B_OK)
        result = archive->AddString("_name", Name());
    return result;
}


ShojiMessageView::~ShojiMessageView()
{
    // the items of the tree are ours, the views are the window's
    std::vector<BListItem*> items;
    for (int32 i = 0; i < fTree->FullListCountItems(); i++)
        items.push_back(fTree->FullListItemAt(i));
    fTree->MakeEmpty();
    for (BListItem* item : items)
        delete item;
    _DeletePopups();
    delete fChange;
}


void ShojiMessageView::AttachedToWindow()
{
    BGroupView::AttachedToWindow();
    if (fChange->Looper() == NULL)
        Window()->AddHandler(fChange);
    fTree->SetTarget(this);
    Connect(fPane, this);
    if (fFilterMenus.empty())
        _AttachPopups();
}


void ShojiMessageView::DetachedFromWindow()
{
    _ClosePreview();
    if (fChange->Looper() != NULL)
        fChange->Looper()->RemoveHandler(fChange);
    BGroupView::DetachedFromWindow();
}


status_t ShojiMessageView::SetData(const BMessage& settings, const BMessage* schema, const BMessage* defaults)
{
    if (_OnlyTablesDiffer(settings, schema)) {
        fDefaults = defaults != NULL ? *defaults : BMessage();
        _RefillTables(settings);
        return B_OK;
    }

    fOriginal = settings;
    fWorking = settings;
    fSchema = schema != NULL ? *schema : BMessage();
    fDefaults = defaults != NULL ? *defaults : BMessage();
    fKnown.clear();

    fAttributes.clear();
    char* name = NULL;
    type_code type = 0;
    for (int32 i = 0; fSchema.GetInfo(B_MESSAGE_TYPE, i, &name, &type, NULL) == B_OK; i++) {
        BMessage attributes;
        if (fSchema.FindMessage(name, &attributes) == B_OK)
            fAttributes[name] = attributes;
    }

    _BuildTree();
    std::string node = fNode;
    BMessage ignored;
    if (!NodeIn(fWorking, node, &ignored))
        node.clear();
    _ShowNode(node);
    return B_OK;
}


// Whether the form that is there can show the new data: the same schema, and nothing differs but the content of its tables (a row that was added or removed, a value in a row).
bool ShojiMessageView::_OnlyTablesDiffer(const BMessage& settings, const BMessage* schema) const
{
    if (Window() == NULL || fPane == NULL || fTables.empty() || !fNode.empty() || !fTreeScroll->IsHidden(fTreeScroll) || !fWaitingButtons.empty())
        return false;
    // (also the same owner, which says its name and whether it can be changed)
    if (fEditable != fBuiltEditable || fRootLabel != fBuiltRootLabel)
        return false;
    if (!fSchema.HasSameData(schema != NULL ? *schema : BMessage(), true, true))
        return false;
    BMessage before(fWorking), after(settings);
    for (const Table& table : fTables) {
        before.RemoveName(table.name.c_str());
        after.RemoveName(table.name.c_str());
    }
    return before.HasSameData(after, true, true);
}


// New data in the form as it is: the form is not made anew, which would be seen (the whole page is drawn again, and the focus and the place in it are lost).
void ShojiMessageView::_RefillTables(const BMessage& settings)
{
    fOriginal = settings;
    fWorking = settings;
    const std::vector<Table> tables = fTables;
    for (const Table& table : tables) {
        ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(table.path.c_str()));
        if (control == NULL)
            continue;
        const int32 selected = control->SelectedRow();
        _FillTable(control, table);
        // (the last row was removed: the one that is the last now is selected)
        if (selected >= control->CountRows() && control->CountRows() > 0)
            control->SelectRow(control->CountRows() - 1);
        _SelectNewRow(control, table.path);
    }
    _UpdateEnabled();
    _PublishAll();
}


bool ShojiMessageView::IsModified() const
{
    return !fWorking.HasSameData(fOriginal, true, true);
}


void ShojiMessageView::SetTarget(BMessenger target)
{
    fTarget = target;
}


void ShojiMessageView::SetEditable(bool editable)
{
    if (fEditable == editable)
        return;
    fEditable = editable;
    _ShowNode(fNode);
}


void ShojiMessageView::SetRootLabel(const char* label)
{
    fRootLabel = label != NULL ? label : "";
    _BuildTree();
    _ShowNode(fNode);
}


void ShojiMessageView::Revert()
{
    if (!fEditable)
        return;
    fWorking = fOriginal;
    _BuildTree();
    BMessage ignored;
    _ShowNode(NodeIn(fWorking, fNode, &ignored) ? fNode : std::string());
    _Changed(NULL, NULL);
}


status_t ShojiMessageView::Defaults()
{
    if (!HasDefaults())
        return B_NOT_SUPPORTED;
    if (!fEditable)
        return B_NOT_ALLOWED;
    fWorking = fDefaults;
    _BuildTree();
    BMessage ignored;
    _ShowNode(NodeIn(fWorking, fNode, &ignored) ? fNode : std::string());
    _Changed(NULL, NULL);
    return B_OK;
}


void ShojiMessageView::CommitPending()
{
    // (a copy: keeping a field can show it again)
    const std::vector<std::string> paths = fTextPaths;
    for (const std::string& path : paths) {
        BTextControl* control = dynamic_cast<BTextControl*>(ControlFor(path.c_str()));
        if (control == NULL || !control->IsEnabled())
            continue;
        std::string current;
        if (GetText(fWorking, path, &current) == B_OK && current != control->Text())
            _ControlChanged(path, control->Text());
    }

    // a cell of a table that is being edited
    const std::vector<Table> tables = fTables;
    for (const Table& table : tables) {
        ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(table.path.c_str()));
        std::string path, text;
        if (control != NULL && control->PendingEdit(&path, &text)) {
            control->EndEdit(false);
            _ControlChanged(path, text);
        }
    }
}


BView* ShojiMessageView::ControlFor(const char* path)
{
    return fPane != NULL ? fPane->FindView(path) : NULL;
}


int32 ShojiMessageView::CountNodes() const
{
    return fTreeScroll->IsHidden(fTreeScroll) ? 0 : fTree->FullListCountItems();
}


bool ShojiMessageView::SelectNode(const std::string& path)
{
    for (int32 i = 0; i < fTree->FullListCountItems(); i++) {
        NodeItem* item = dynamic_cast<NodeItem*>(fTree->FullListItemAt(i));
        if (item != NULL && item->Path() == path) {
            CommitPending();
            _ShowNode(path);
            return true;
        }
    }
    // no tree: the fields of the message itself are what there is
    if (path.empty() && fTree->FullListCountItems() == 0) {
        _ShowNode(path);
        return true;
    }
    return false;
}


void ShojiMessageView::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case kMsgText:
        {
            const char* path;
            BTextControl* control;
            if (message->FindString("path", &path) == B_OK
                    && (control = dynamic_cast<BTextControl*>(ControlFor(path))) != NULL)
                _ControlChanged(path, control->Text());
            break;
        }
        case kMsgAction:
        {
            // a button is no value: the target is told that it was pressed, and nothing changes in the working copy
            const char* path;
            // (a button that listens to an update is the revert button of its field: it answers its master, the owner is not asked)
            if (message->FindString("path", &path) == B_OK && _IsBound(path)) {
                if (!_OpenUrlOf(path))
                    _AnswerDefault(path);
                break;
            }
            // (a link button with an address of its own: the page is opened, there is nothing to ask the owner)
            if (message->FindString("path", &path) == B_OK) {
                const BMessage attributes = _SchemaOf(_SchemaKey(path));
                const char* link;
                if (attributes.FindString(form::kAttrLink, &link) == B_OK) {
                    BUrl url(link, true);
                    if (url.IsValid())
                        url.OpenWithPreferredApplication();
                    break;
                }
            }
            if (message->FindString("path", &path) == B_OK && fTarget.IsValid()) {
                // (a button that acts on the selected row of a table: the owner is told which; after a question it is the row that the question was about)
                const std::string acts = message->HasString("acts") ? std::string(message->GetString("acts", "")) : _RowActionPath(path);
                if (acts.empty())
                    break;
                if (message->GetBool("asked", false)) {
                    if (message->GetInt32("which", -1) != 1)
                        break;
                } else {
                    CommitPending();
                    const std::string question = _QuestionOf(path);
                    if (!question.empty()) {
                        _AskFirst(*message, path, acts, question);
                        break;
                    }
                }
                // (the row that is added is selected when the owner has answered with it)
                std::map<std::string, std::string>::const_iterator adds = fNewButtons.find(path);
                if (adds != fNewButtons.end()) {
                    if (ShojiTableControl* table = dynamic_cast<ShojiTableControl*>(ControlFor(adds->second.c_str())))
                        fNewRow[adds->second] = table->CountRows();
                }
                BMessage action(form::kAction);
                action.AddString(form::kFieldPath, acts.c_str());
                action.AddInt32(form::kFieldProtocol, form::kProtocol);
                fTarget.SendMessage(&action);
                // the line that the button shows its result in says that the answer is awaited, instead of the one of the last time (no icon): the only place that tells the state of the work
                const char* shows;
                BStringView* line;
                if (message->FindString("shows", &shows) == B_OK && (line = dynamic_cast<BStringView*>(ControlFor(shows))) != NULL) {
                    Waiting waiting;
                    waiting.button = path;
                    waiting.line = shows;
                    waiting.text = line->Text();
                    if (BTextToolTip* tip = dynamic_cast<BTextToolTip*>(line->ToolTip()))
                        waiting.tip = tip->Text();
                    fWaitingButtons.push_back(waiting);
                    line->SetText("Waiting for reply...");
                    line->SetToolTip((const char*)NULL);
                    // (the button waits, too: the form is made again from the answer, which enables it)
                    if (BControl* button = dynamic_cast<BControl*>(ControlFor(path)))
                        button->SetEnabled(false);
                    if (BGroupView* group = dynamic_cast<BGroupView*>(line->Parent())) {
                        for (int32 i = 0; i < group->CountChildren(); i++) {
                            if (dynamic_cast<IconView*>(group->ChildAt(i)) != NULL)
                                group->ChildAt(i)->Hide();
                        }
                    }
                }
            }
            break;
        }
        case kMsgBool:
        {
            const char* path;
            BCheckBox* control;
            if (message->FindString("path", &path) == B_OK
                    && (control = dynamic_cast<BCheckBox*>(ControlFor(path))) != NULL) {
                const bool on = control->Value() == B_CONTROL_ON;
                // (a click on a check box leaves the focus in the field that is typed in: that is kept first, the box may depend on it)
                CommitPending();
                _ControlChanged(path, on ? "true" : "false");
            }
            break;
        }
        case kMsgTyping:
            _UpdateEnabled();
            break;
        case kMsgChoice:
        {
            const char* path;
            const char* value;
            if (message->FindString("path", &path) == B_OK && message->FindString("value", &value) == B_OK)
                _ControlChanged(path, value);
            break;
        }
        case kMsgList:
        {
            const char* name;
            std::string node;
            const char* nodePath = "";
            message->FindString("node", &nodePath);
            node = nodePath;
            if (message->FindString("name", &name) == B_OK)
                _ApplyList(node, name);
            break;
        }
        case form::kSetData:
            _HandleSetData(message);
            break;
        case form::kGetData:
        {
            BMessage reply(B_REPLY);
            reply.AddMessage(form::kFieldSettings, &fWorking);
            reply.AddInt32(form::kFieldProtocol, form::kProtocol);
            reply.AddInt32(form::kFieldResult, B_OK);
            if (message->IsSourceWaiting())
                message->SendReply(&reply);
            break;
        }
        case form::kActionDone:
        {
            // the answer to a button changed no data: its button works again and its line says what it said before (the controls are those of the form that was there when it was pressed)
            const char* only = NULL;
            message->FindString(form::kFieldPath, &only);
            std::vector<Waiting> remaining;
            for (const Waiting& waiting : fWaitingButtons) {
                if (only != NULL && waiting.button != only) {
                    remaining.push_back(waiting);
                    continue;
                }
                if (BControl* button = dynamic_cast<BControl*>(ControlFor(waiting.button.c_str())))
                    button->SetEnabled(fEditable);
                if (BStringView* line = dynamic_cast<BStringView*>(ControlFor(waiting.line.c_str()))) {
                    line->SetText(waiting.text.c_str());
                    line->SetToolTip(waiting.tip.empty() ? (const char*)NULL : waiting.tip.c_str());
                    if (BGroupView* group = dynamic_cast<BGroupView*>(line->Parent())) {
                        for (int32 i = 0; i < group->CountChildren(); i++) {
                            if (dynamic_cast<IconView*>(group->ChildAt(i)) != NULL && group->ChildAt(i)->IsHidden())
                                group->ChildAt(i)->Show();
                        }
                    }
                }
            }
            fWaitingButtons = remaining;
            break;
        }
        case form::kRevert:
            Revert();
            _Reply(message, B_OK);
            break;
        case form::kDefaults:
            _Reply(message, Defaults());
            break;
        case kMsgNumber:
        {
            const char* path;
            BView* control;
            if (message->FindString("path", &path) != B_OK || (control = ControlFor(path)) == NULL)
                break;
            if (BSpinner* spinner = dynamic_cast<BSpinner*>(control))
                _ControlChanged(path, std::to_string(spinner->Value()));
            else if (BDecimalSpinner* decimal = dynamic_cast<BDecimalSpinner*>(control))
                _ControlChanged(path, detail::NumberText(decimal->Value()));
            else if (ValueSlider* slider = dynamic_cast<ValueSlider*>(control))
                _ControlChanged(path, slider->ValueText());
            break;
        }
        case kMsgDate:
        {
            const char* path;
            ShojiDateControl* control;
            if (message->FindString("path", &path) == B_OK && (control = dynamic_cast<ShojiDateControl*>(ControlFor(path))) != NULL)
                _ControlChanged(path, control->DateText().String());
            break;
        }
        case kMsgRow:
            _PublishUpdate(message->GetString("table", ""));
            _UpdateRowButtons();
            _UpdatePreview();
            break;
        case kMsgPreview:
        {
            const char* path;
            if (message->FindString("path", &path) == B_OK) {
                CommitPending();
                _OpenPreview(path);
            }
            break;
        }
        case kMsgInvoke:
        {
            // a double click on a row: the button of the table that the schema names is pressed for it
            for (const Table& table : fTables) {
                if (table.path != message->GetString("table", ""))
                    continue;
                const std::string key = ChildPath(table.node.empty() ? std::string() : _SchemaKey(table.node), table.name);
                const std::string button = ChildPath(table.node, _SchemaOf(key).GetString(form::kAttrInvoke, ""));
                if (_IsBound(button))
                    _AnswerDefault(button);
                break;
            }
            break;
        }
        case form::kUpdated:
            _TakeAnswer(*message);
            break;
        case kMsgPopup:
        {
            // (a value of the list: it is in the field already, as typing it would have put it there)
            const char* path;
            const char* value;
            if (message->FindString("path", &path) == B_OK && message->FindString("value", &value) == B_OK) {
                if (BTextControl* control = dynamic_cast<BTextControl*>(ControlFor(path)))
                    control->SetText(value);
                _ControlChanged(path, value);
            }
            break;
        }
        case kMsgTable:
        {
            const char* path;
            const char* value;
            int32 from, to;
            if (message->FindInt32("reorder_from", &from) == B_OK && message->FindInt32("reorder_to", &to) == B_OK) {
                _ReorderRows(message->GetString("table", ""), from, to);
            } else if (message->GetBool("action", false) && message->FindString("path", &path) == B_OK) {
                // (a link of a cell that asks the owner: like a button of that cell)
                if (fTarget.IsValid()) {
                    BMessage action(form::kAction);
                    action.AddString(form::kFieldPath, path);
                    action.AddInt32(form::kFieldProtocol, form::kProtocol);
                    fTarget.SendMessage(&action);
                }
            } else if (message->FindString("path", &path) == B_OK && message->FindString("value", &value) == B_OK) {
                _ControlChanged(path, value);
            }
            break;
        }
        case kMsgSelect:
        {
            NodeItem* item = dynamic_cast<NodeItem*>(fTree->FullListItemAt(fTree->FullListCurrentSelection()));
            if (item != NULL && item->Path() != fNode) {
                CommitPending();
                _ShowNode(item->Path());
            }
            break;
        }
        default:
            BGroupView::MessageReceived(message);
            break;
    }
}


// The schema of a field or a node, by its path key without indexes (`nested.items.name`).
BMessage ShojiMessageView::_SchemaOf(const std::string& key) const
{
    std::map<std::string, BMessage>::const_iterator found = fAttributes.find(key);
    return found != fAttributes.end() ? found->second : BMessage();
}


// The path key of a node as the schema has it: the names of the fields, without the index of an array of messages.
std::string ShojiMessageView::_SchemaKey(const std::string& path) const
{
    std::vector<std::string> segments, names;
    if (!SplitPath(path, &segments))
        return std::string();

    BMessage current(fWorking);
    for (const std::string& segment : segments) {
        Step step;
        if (!ResolveSegment(segment, detail::InfoOf(current), &step)) {
            names.push_back(segment);
            break;
        }
        names.push_back(step.name);
        BMessage child;
        if (current.FindMessage(step.name.c_str(), (int32)step.index, &child) != B_OK)
            break;
        current = child;
    }
    return JoinPath(names);
}


std::string ShojiMessageView::_LabelOf(const BMessage& schema, const std::string& name) const
{
    const char* label = NULL;
    if (schema.FindString(form::kAttrLabel, &label) == B_OK && label != NULL && label[0] != '\0')
        return label;
    return Humanize(name);
}


// The fields of a node in the order they are shown: those of the data as it was set, then the others. A list that was emptied has no field left in the working
// copy and has to stay in the form, so the fields are remembered.
void ShojiMessageView::_Learn(const std::string& node, const BMessage& message)
{
    std::vector<Known>& known = fKnown[node];

    auto learn = [&known](const BMessage& from) {
        char* name = NULL;
        type_code type = 0;
        int32 count = 0;
        for (int32 i = 0; from.GetInfo(B_ANY_TYPE, i, &name, &type, &count) == B_OK; i++) {
            if (type == B_MESSAGE_TYPE)
                continue;
            std::vector<Known>::iterator at = std::find_if(known.begin(), known.end(),
                [name](const Known& k) { return k.name == name; });
            if (at == known.end())
                known.push_back(Known{name, type, count > 1});
            else if (count > 1)
                at->list = true;
        }
    };

    BMessage other;
    if (NodeIn(fOriginal, node, &other))
        learn(other);
    learn(message);
    if (NodeIn(fDefaults, node, &other))
        learn(other);
}


// The tree: the fields of the message itself, then a node for every nested message (an array of messages has one for each). A message without a nested
// message needs no tree.
void ShojiMessageView::_BuildTree()
{
    std::vector<BListItem*> old;
    for (int32 i = 0; i < fTree->FullListCountItems(); i++)
        old.push_back(fTree->FullListItemAt(i));
    fTree->MakeEmpty();
    for (BListItem* item : old)
        delete item;

    // (a message that the schema shows as a table is no node of the tree)
    bool nodes = false;
    char* fieldName = NULL;
    type_code fieldType = 0;
    for (int32 i = 0; fWorking.GetInfo(B_ANY_TYPE, i, &fieldName, &fieldType, NULL) == B_OK; i++) {
        if (fieldType == B_MESSAGE_TYPE && !IsTableKind(_SchemaOf(fieldName)))
            nodes = true;
    }
    if (!nodes) {
        if (!fTreeScroll->IsHidden(fTreeScroll))
            fTreeScroll->Hide();
        return;
    }

    fTree->AddItem(new NodeItem(fRootLabel.String(), std::string(), 0));
    _AddNodes(fWorking, std::string(), std::string(), 1);
    while (fTreeScroll->IsHidden(fTreeScroll))
        fTreeScroll->Show();
}


void ShojiMessageView::_AddNodes(const BMessage& message, const std::string& prefix, const std::string& key, int32 level)
{
    const FieldInfo info = detail::InfoOf(message);
    char* name = NULL;
    type_code type = 0;
    int32 count = 0;
    for (int32 i = 0; message.GetInfo(B_MESSAGE_TYPE, i, &name, &type, &count) == B_OK; i++) {
        const std::string fieldName = name;
        const std::string fieldKey = ChildPath(key, fieldName);
        const BMessage attributes = _SchemaOf(fieldKey);
        if (attributes.GetBool(form::kAttrHidden, false) || IsTableKind(attributes))
            continue;

        for (int32 index = 0; index < count; index++) {
            // a node whose message cannot be named cannot be edited
            const std::string segment = SegmentFor(fieldName, (size_t)index, (size_t)count, info);
            if (segment.empty())
                continue;
            const std::string path = ChildPath(prefix, segment);

            std::string label = _LabelOf(attributes, fieldName);
            if (count > 1)
                label += " " + std::to_string(index + 1);
            fTree->AddItem(new NodeItem(label.c_str(), path, (uint32)level));

            BMessage child;
            if (message.FindMessage(name, index, &child) == B_OK)
                _AddNodes(child, path, fieldKey, level + 1);
        }
    }
}


// shows the controls of a node, and selects it in the tree
void ShojiMessageView::_ShowNode(const std::string& path)
{
    fNode = path;
    fBuiltEditable = fEditable;
    fBuiltRootLabel = fRootLabel;

    BGridView* pane = new BGridView("sen:node");
    pane->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    fTextPaths.clear();
    // (the widths that the user gave the columns of the tables stay, also when the form is made again)
    for (const Table& shownTable : fTables) {
        if (ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(shownTable.path.c_str()))) {
            fTableWidths[shownTable.path] = control->UserWidths();
            fTableSelection[shownTable.path] = control->SelectedRow();
        }
    }
    fTables.clear();
    fBindings.clear();
    fWaitingButtons.clear();
    fRowButtons.clear();
    fTableTitles.clear();
    fNewButtons.clear();
    _FillPane(pane, path);
    _RegisterBindings();

    BView* old = fPane;
    _DeletePopups();
    fPaneHolder->GroupLayout()->RemoveView(old);
    old->RemoveSelf();
    delete old;
    fPane = pane;
    fPaneHolder->GroupLayout()->AddView(pane);
    if (Window() != NULL) {
        Connect(pane, this);
        _AttachPopups();
    }
    _UpdateEnabled();
    _PublishAll();

    for (int32 i = 0; i < fTree->FullListCountItems(); i++) {
        NodeItem* item = dynamic_cast<NodeItem*>(fTree->FullListItemAt(i));
        if (item != NULL && item->Path() == path) {
            if (fTree->FullListCurrentSelection() != i)
                fTree->Select(fTree->IndexOf(item));
            break;
        }
    }
}


// The form follows the window: the pane is as wide as the window lets it be. What limits it are the controls that are only as wide as they need to be (a button, a label, a menu bar): the layout
// takes the smallest maximum of a column. They keep their size and stay at the left of their column, and the controls that can use more width (the menus, the text fields and the
// tables, which have the alignment "full width") take the rest.
static void StretchControls(BGridLayout* layout)
{
    for (int32 i = 0; i < layout->CountItems(); i++) {
        BLayoutItem* item = layout->BLayout::ItemAt(i);
        const BSize limit = item->MaxSize();
        if (limit.width >= B_SIZE_UNLIMITED / 2)
            continue;
        const BAlignment alignment = item->Alignment();
        item->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
        if (alignment.horizontal != B_ALIGN_USE_FULL_WIDTH && alignment.horizontal != B_ALIGN_LEFT)
            item->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, alignment.vertical));
    }
    layout->SetColumnWeight(1, 100.0f);
}


void ShojiMessageView::_FillPane(BGridView* pane, const std::string& node)
{
    BGridLayout* layout = pane->GridLayout();
    int32 row = 0;

    BMessage message;
    if (NodeIn(fWorking, node, &message)) {
        _Learn(node, message);
        const std::string key = node.empty() ? std::string() : _SchemaKey(node);

        // the fields that are there, and the lists that were emptied; in the order of the schema where it has one
        struct Shown {
            Known       field;
            double      order;
            bool        table = false;      ///< a message that is shown as a table
            std::string kind;
        };
        std::vector<Shown> shown;
        const std::vector<Known>& known = fKnown[node];
        // the text fields that a button shows beside itself (`shows`): they have no line of their own
        std::set<std::string> besideButton;
        fBeside.clear();
        fBesideFields.clear();        fPopups.clear();

        for (size_t i = 0; i < known.size(); i++) {
            const BMessage attributes = _SchemaOf(ChildPath(key, known[i].name));
            const char* kindOfField = NULL;
            const char* shows = NULL;
            const char* beside = NULL;
            if (attributes.FindString(form::kAttrKind, &kindOfField) == B_OK && strcmp(kindOfField, form::kKindButton) == 0
                    && attributes.FindString(form::kAttrShows, &shows) == B_OK)
                besideButton.insert(shows);
            // (a button or a text field that stands in the line of another field has no line of its own)
            if (attributes.FindString(form::kAttrBeside, &beside) == B_OK) {
                if (kindOfField != NULL && strcmp(kindOfField, form::kKindButton) == 0)
                    fBeside[beside].push_back(known[i].name);
                else
                    fBesideFields[beside] = known[i].name;
                besideButton.insert(known[i].name);
            }
        }
        for (size_t i = 0; i < known.size(); i++) {
            const BMessage attributes = _SchemaOf(ChildPath(key, known[i].name));
            if (attributes.GetBool(form::kAttrHidden, false) || besideButton.count(known[i].name) != 0)
                continue;
            Known field = known[i];
            if (attributes.GetBool(form::kAttrList, false))
                field.list = true;

            type_code have = 0;
            int32 count = 0;
            const bool present = message.GetInfo(known[i].name.c_str(), &have, &count) == B_OK;
            if (!present && !(field.list && detail::IsText(field.type)))
                continue;
            if (present && have != field.type)
                continue;       // (the type of a field is what it was; one that changed is not edited under the old one)
            shown.push_back(Shown{field, (double)attributes.GetInt32(form::kAttrOrder, (int32)i)});
        }

        // the messages that the schema makes tables (`kind = table` or `properties`), after the other fields unless the schema has an order
        char* messageName = NULL;
        type_code messageType = 0;
        for (int32 i = 0; message.GetInfo(B_MESSAGE_TYPE, i, &messageName, &messageType, NULL) == B_OK; i++) {
            const BMessage attributes = _SchemaOf(ChildPath(key, messageName));
            std::string kind;
            if (attributes.GetBool(form::kAttrHidden, false) || !IsTableKind(attributes, &kind))
                continue;
            shown.push_back(Shown{Known{messageName, B_MESSAGE_TYPE, false},
                (double)attributes.GetInt32(form::kAttrOrder, (int32)(known.size() + i)), true, kind});
        }
        // the tables that the schema has and the message has no rows for (an array without values is no field of the message): shown empty, with the titles of their columns
        for (const std::pair<const std::string, BMessage>& entry : fAttributes) {
            std::string tableKind;
            if (!IsTableKind(entry.second, &tableKind) || tableKind != form::kKindTable || entry.second.GetBool(form::kAttrHidden, false))
                continue;
            std::string name;
            if (key.empty()) {
                name = entry.first;
            } else if (entry.first.compare(0, key.size() + 1, key + ".") == 0) {
                name = entry.first.substr(key.size() + 1);
            } else {
                continue;
            }
            type_code presentType = 0;
            if (name.empty() || name.find('.') != std::string::npos || message.GetInfo(name.c_str(), &presentType) == B_OK)
                continue;
            shown.push_back(Shown{Known{name, B_MESSAGE_TYPE, false}, (double)entry.second.GetInt32(form::kAttrOrder, (int32)(known.size() + shown.size())), true, "table"});
        }
        std::stable_sort(shown.begin(), shown.end(), [](const Shown& a, const Shown& b) { return a.order < b.order; });

        // fields of the same group stand in a box with that title
        BGridView* group = NULL;
        std::string groupName;
        int32 groupRow = 0;
        std::vector<BGridLayout*> groups;
        // a box in the box of a group (`subgroup`), and how far each such box is indented: its labels are that much narrower, so that the controls stay in line
        BGridView* inner = NULL;
        std::string innerName;
        int32 innerRow = 0;
        std::map<BGridLayout*, float> indents;
        auto makeBox = [&groups](const std::string& title, BGridView** grid) {
            *grid = new BGridView("sen:group", B_USE_DEFAULT_SPACING, B_USE_HALF_ITEM_SPACING);
            (*grid)->GridLayout()->SetInsets(B_USE_DEFAULT_SPACING, B_USE_HALF_ITEM_SPACING, B_USE_DEFAULT_SPACING, B_USE_HALF_ITEM_SPACING);
            groups.push_back((*grid)->GridLayout());
            BBox* box = new BBox("sen:box");
            box->SetLabel(title.c_str());
            box->AddChild(*grid);
            box->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
            return box;
        };
        for (const Shown& item : shown) {
            const BMessage about = _SchemaOf(ChildPath(key, item.field.name));
            const std::string name = about.GetString(form::kAttrGroup, "");
            if (!name.empty()) {
                if (group == NULL || name != groupName) {
                    layout->AddView(makeBox(name, &group), 0, row++, 2, 1);
                    groupName = name;
                    groupRow = 0;
                    inner = NULL;
                }
                BGridView* into = group;
                int32* at = &groupRow;
                const std::string sub = about.GetString(form::kAttrSubgroup, "");
                if (sub.empty())
                    inner = NULL;
                else {
                    if (inner == NULL || sub != innerName) {
                        BBox* box = makeBox(sub, &inner);
                        group->GridLayout()->AddView(box, 0, groupRow++, 2, 1);
                        float left = 0;
                        inner->GridLayout()->GetInsets(&left, NULL, NULL, NULL);
                        indents[inner->GridLayout()] = box->InnerFrame().left + left;
                        innerName = sub;
                        innerRow = 0;
                    }
                    into = inner;
                    at = &innerRow;
                }
                if (item.table)
                    _AddTable(into, at, node, key, item.field.name, item.kind);
                else
                    _AddField(into, at, node, key, item.field, message);
                continue;
            }
            group = NULL;
            if (item.table)
                _AddTable(pane, &row, node, key, item.field.name, item.kind);
            else
                _AddField(pane, &row, node, key, item.field, message);
        }
        // the controls start at the same place in all boxes, right after the widest label: the column of the labels takes no more, else a table that spans both columns
        // would share its width between them
        std::vector<BGridLayout*> all(groups);
        all.push_back(layout);
        float labels = 0;
        for (BGridLayout* each : all) {
            const BLayout* items = each;
            for (int32 i = 0; i < each->CountRows(); i++) {
                BLayoutItem* label = each->ItemAt(0, i);
                BLayoutItem* control = each->ItemAt(1, i);
                // (what spans both columns is no label: the cell next to it holds a mark of the layout that is not one of its items)
                if (label != NULL && label != control && (control == NULL || items->IndexOfItem(control) >= 0))
                    labels = std::max(labels, label->PreferredSize().width + (indents.count(each) != 0 ? indents[each] : 0));
            }
        }
        // (the title of a table counts like a label unless it is a sentence: then its buttons follow it)
        const float longest = labels * 1.4f;
        for (BView* title : fTableTitles) {
            const float width = title->PreferredSize().width;
            if (labels == 0 || width <= longest)
                labels = std::max(labels, width);
        }
        if (labels > 0) {
            for (BView* title : fTableTitles)
                title->SetExplicitMinSize(BSize(std::max(labels, title->PreferredSize().width), B_SIZE_UNSET));
            for (BGridLayout* each : all) {
                const float width = labels - (indents.count(each) != 0 ? indents[each] : 0);
                each->SetMinColumnWidth(0, width);
                each->SetMaxColumnWidth(0, width);
            }
        }
        for (BGridLayout* each : groups)
            StretchControls(each);
    }

    if (row == 0) {
        BStringView* note = new BStringView("sen:note", B_TRANSLATE("There is nothing to set here."));
        note->SetHighUIColor(B_PANEL_TEXT_COLOR, B_DARKEN_1_TINT);
        layout->AddView(note, 0, row++, 2, 1);
    }
    StretchControls(layout);
    // keep the rows together at the top
    layout->AddItem(BSpaceLayoutItem::CreateGlue(), 0, row, 2, 1);
    layout->SetRowWeight(row, 100.0f);
}


/**
 * The line of a text that only shows: the text, and if the schema of the field names a state field (`state_field`) the icon of that state before it, and a detail field (`detail_field`) the
 * tool tip. Plain text view if the schema asks for nothing of it. @p name is the name of the text view (its path).
 */
static BView* MakeStatusLine(const std::string& name, const std::string& text, const BMessage& attributes, const BMessage& message, const char* help)
{
    auto fieldText = [&](const char* attribute) {
        const char* field = NULL;
        std::string value;
        if (attributes.FindString(attribute, &field) == B_OK && field != NULL && GetText(message, EscapeSegment(field), &value) == B_OK)
            return value;
        return std::string();
    };
    const std::string state = fieldText(form::kAttrStateField);
    std::string detail = fieldText(form::kAttrDetailField);

    BStringView* shown = new BStringView(name.c_str(), text.c_str());
    shown->SetTruncation(B_TRUNCATE_END);
    shown->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 8, B_SIZE_UNSET));
    shown->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
    shown->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    if (detail.empty() && help != NULL)
        detail = help;
    if (detail.empty())
        detail = text;
    if (!detail.empty())
        shown->SetToolTip(detail.c_str());

    font_height height;
    be_plain_font->GetHeight(&height);
    BBitmap* icon = state.empty() ? NULL : ShojiStateIcon(state, ceilf(height.ascent + height.descent + height.leading) + 4);
    if (icon == NULL)
        return shown;

    BGroupView* line = new BGroupView(B_HORIZONTAL, be_control_look->DefaultItemSpacing() / 2);
    line->GroupLayout()->SetInsets(0, 0, 0, 0);
    IconView* iconView = new IconView(icon);
    if (!detail.empty())
        iconView->SetToolTip(detail.c_str());
    line->GroupLayout()->AddView(iconView);
    line->GroupLayout()->AddView(shown);
    line->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
    line->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    return line;
}


void ShojiMessageView::_AddField(BGridView* pane, int32* row, const std::string& node, const std::string& key, const Known& field,
    const BMessage& message)
{
    BGridLayout* layout = pane->GridLayout();
    const BMessage attributes = _SchemaOf(ChildPath(key, field.name));
    const std::string label = _LabelOf(attributes, field.name);
    const char* help = NULL;
    attributes.FindString(form::kAttrHelp, &help);
    const std::string fieldPath = ChildPath(node, field.name);

    type_code have = 0;
    int32 values = 0;
    message.GetInfo(field.name.c_str(), &have, &values);
    const size_t count = (size_t)values;
    const FieldInfo info = detail::InfoOf(message);

    // a line with a label and a note, for what cannot be edited here (the value is kept as it is)
    auto readOnly = [&](const std::string& note) {
        BStringView* name = new BStringView(fieldPath.c_str(), label.c_str());
        name->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
        BStringView* text = new BStringView("sen:note", note.c_str());
        text->SetHighUIColor(B_PANEL_TEXT_COLOR, B_DARKEN_1_TINT);
        layout->AddView(name, 0, *row);
        layout->AddView(text, 1, *row);
        (*row)++;
    };

    if (!detail::IsText(field.type)) {
        std::string note = "(";
        note += TypeName(field.type);
        note += ", not editable here)";
        readOnly(note);
        return;
    }

    // a list: all values of the field in one control
    if (field.list) {
        std::vector<std::string> texts;
        bool addressable = true;
        for (size_t i = 0; i < count && addressable; i++) {
            const std::string segment = SegmentFor(field.name, i, count, info);
            std::string text;
            if (segment.empty() || GetText(message, EscapeSegment(segment), &text) != B_OK)
                addressable = false;
            else
                texts.push_back(text);
        }
        if (!addressable) {
            readOnly("(values with names that clash, not editable here)");
            return;
        }

        ShojiListControl* list = new ShojiListControl(fieldPath.c_str(), kListSeparator);
        list->SetListText(sen::list::Join(texts, kListSeparator).c_str());
        BMessage* changed = new BMessage(kMsgList);
        changed->AddString("node", node.c_str());
        changed->AddString("name", field.name.c_str());
        list->SetMessage(changed);
        list->SetEnabled(fEditable);
        if (help != NULL)
            list->SetToolTip(help);

        BStringView* name = new BStringView("sen:label", label.c_str());
        name->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
        layout->AddView(name, 0, *row);
        list->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_TOP));
        layout->AddView(list, 1, *row);
        (*row)++;
        return;
    }

    const std::string segment = SegmentFor(field.name, 0, 1, info);
    std::string text;
    if (segment.empty() || GetText(message, EscapeSegment(segment), &text) != B_OK) {
        readOnly("(not editable here)");
        return;
    }
    const std::string path = ChildPath(node, segment);

    const char* kindText = NULL;
    attributes.FindString(form::kAttrKind, &kindText);
    const std::string kind = kindText != NULL ? kindText : "";

    // a font and its size, with a sample; the choices are the families that are suggested
    if (kind == form::kKindFont) {
        std::vector<std::string> suggested;
        const char* family;
        for (int32 i = 0; attributes.FindString(form::kAttrChoices, i, &family) == B_OK; i++)
            suggested.push_back(family);
        BMessage* chosen = new BMessage(kMsgChoice);
        chosen->AddString("path", path.c_str());
        ShojiFontControl* font = new ShojiFontControl(path.c_str(), suggested, chosen);
        font->SetValue(text);
        font->SetEnabled(fEditable);
        for (BButton* button : _BesideButtons(node, key, field.name))
            font->AddButton(button);
        if (help != NULL)
            font->SetToolTip(help);
        BStringView* name = new BStringView("sen:label", label.c_str());
        name->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
        layout->AddView(name, 0, *row);
        layout->AddView(font, 1, *row);
        (*row)++;
        return;
    }

    // the button that opens a preview of the selected row: at the left, below the fields that make the look
    if (kind == form::kKindPreview) {
        BMessage* pressed = new BMessage(kMsgPreview);
        pressed->AddString("path", path.c_str());
        BButton* button = new BButton(path.c_str(), label.c_str(), pressed);
        button->SetEnabled(fEditable);
        if (help != NULL)
            button->SetToolTip(help);
        const std::vector<BButton*> beside = _BesideButtons(node, key, field.name);
        BGroupView* left = new BGroupView(B_HORIZONTAL, beside.empty() ? 0 : B_USE_SMALL_SPACING);
        left->GroupLayout()->SetInsets(0, 0, 0, 0);
        left->GroupLayout()->AddView(button);
        for (BButton* each : beside)
            left->GroupLayout()->AddView(each);
        left->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
        // (with more than the one button the line spans both columns: it would make the column of the labels wider)
        layout->AddView(left, 0, *row, beside.empty() ? 1 : 2, 1);
        (*row)++;
        return;
    }

    // a text over several lines that only shows: in the column of the controls, or without a label over the whole width
    if (kind == form::kKindNote) {
        ShojiNoteView* note = new ShojiNoteView(path.c_str(), attributes.HasString(form::kAttrBindToUpdateMsg) ? 3 : 1);
        note->SetText(text);
        const bool spans = *attributes.GetString(form::kAttrLabel, "") == '\0';
        layout->AddView(note, spans ? 0 : 1, *row, spans ? 2 : 1, 1);
        (*row)++;
        return;
    }

    // a button: pressing it asks the owner of the settings to do something (a field of the type bool that is never stored); it stands in the column of the controls
    if (kind == form::kKindButton) {
        BMessage* pressed = new BMessage(kMsgAction);
        pressed->AddString("path", path.c_str());
        const char* resultField = NULL;
        if (attributes.FindString(form::kAttrShows, &resultField) == B_OK)
            pressed->AddString("shows", ChildPath(node, resultField).c_str());
        BButton* button = new BButton(path.c_str(), label.c_str(), pressed);
        button->SetEnabled(fEditable);
        SetIconOfType(button, attributes);
        if (help != NULL)
            button->SetToolTip(help);
        // the text that the button shows (what came of it) stands in the same line, in the column of the controls (under the menu above it, with room for the text); the button is
        // in the column of the labels, at its right edge, where the labels end
        const char* shows = NULL;
        std::string shownText;
        if (attributes.FindString(form::kAttrShows, &shows) == B_OK && GetText(message, EscapeSegment(shows), &shownText) == B_OK) {
            // (in a line of its own with room before it: a button that is given the width of its column would fill it, an alignment does not make it smaller)
            BGroupView* right = new BGroupView(B_HORIZONTAL, 0);
            right->GroupLayout()->SetInsets(0, 0, 0, 0);
            right->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
            right->GroupLayout()->AddView(button);
            right->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
            layout->AddView(right, 0, *row);
            BView* result = MakeStatusLine(ChildPath(node, shows), shownText, _SchemaOf(ChildPath(key, shows)), message, NULL);
            layout->AddView(result, 1, *row);
        } else {
            button->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
            layout->AddView(button, 1, *row);
        }
        (*row)++;
        return;
    }

    // a text that is only shown (the owner makes it: the place that was found, a state), selectable by being in a text field that cannot be edited
    if (attributes.GetBool(form::kAttrReadOnly, false) && field.type != B_BOOL_TYPE) {
        BStringView* name = new BStringView("sen:label", label.c_str());
        name->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
        BView* shown = MakeStatusLine(path, text, attributes, message, help);
        layout->AddView(name, 0, *row);
        layout->AddView(shown, 1, *row);
        (*row)++;
        return;
    }

    if (field.type == B_BOOL_TYPE) {
        BMessage* changed = new BMessage(kMsgBool);
        changed->AddString("path", path.c_str());
        BCheckBox* checkBox = new BCheckBox(path.c_str(), label.c_str(), changed);
        checkBox->SetValue(text == "true" ? B_CONTROL_ON : B_CONTROL_OFF);
        checkBox->SetEnabled(fEditable);
        if (help != NULL)
            checkBox->SetToolTip(help);
        // a text field in the same line (`beside`): the check box in the column of the labels, the field in the column of the controls
        std::map<std::string, std::string>::const_iterator partner = fBesideFields.find(field.name);
        if (partner != fBesideFields.end()) {
            const BMessage partnerAttributes = _SchemaOf(ChildPath(key, partner->second));
            const std::string partnerSegment = SegmentFor(partner->second, 0, 1, info);
            std::string partnerText;
            if (!partnerSegment.empty() && GetText(message, EscapeSegment(partnerSegment), &partnerText) == B_OK) {
                const char* partnerHelp = NULL;
                partnerAttributes.FindString(form::kAttrHelp, &partnerHelp);
                const char* partnerKind = NULL;
                partnerAttributes.FindString(form::kAttrKind, &partnerKind);
                const std::string partnerPath = ChildPath(node, partnerSegment);
                BTextControl* partnerControl = _PlainTextControl(partnerPath, partnerText, partnerKind != NULL && strcmp(partnerKind, form::kKindSecret) == 0, partnerHelp);
                checkBox->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
                layout->AddView(checkBox, 0, *row);
                // buttons at the end of the line of that field (a `Get key...` beside the API key): field and buttons in a group, as in the line of any other field
                const std::vector<BButton*> partnerButtons = _BesideButtons(node, key, partner->second);
                if (partnerButtons.empty())
                    layout->AddView(partnerControl, 1, *row);
                else {
                    BGroupView* cell = new BGroupView(B_HORIZONTAL, B_USE_DEFAULT_SPACING);
                    cell->GroupLayout()->SetInsets(0, 0, 0, 0);
                    cell->GroupLayout()->AddView(partnerControl);
                    for (BButton* button : partnerButtons)
                        cell->GroupLayout()->AddView(button);
                    cell->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
                    layout->AddView(cell, 1, *row);
                }
                fTextPaths.push_back(partnerPath);
                (*row)++;
                return;
            }
        }
        layout->AddView(checkBox, 0, *row, 2, 1);
        (*row)++;
        return;
    }

    // a date: the date control of the Time preferences (a time of day needs a text field)
    if (field.type == B_TIME_TYPE && ShojiDateControl::IsDateText(text.c_str())) {
        BMessage* changed = new BMessage(kMsgDate);
        changed->AddString("path", path.c_str());
        ShojiDateControl* date = new ShojiDateControl(path.c_str(), changed);
        date->SetDateText(text.c_str());
        date->SetEnabled(fEditable);
        date->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
        if (help != NULL)
            date->SetToolTip(help);
        BStringView* name = new BStringView("sen:label", label.c_str());
        layout->AddView(name, 0, *row);
        layout->AddView(date, 1, *row);
        (*row)++;
        return;
    }

    type_code choicesType = 0;
    int32 choiceCount = 0;
    const bool hasChoices = attributes.GetInfo(form::kAttrChoices, &choicesType, &choiceCount) == B_OK && choicesType == B_STRING_TYPE && choiceCount > 0;

    // a number with a range: a spinner, or a slider if the schema says so
    double low = 0, high = 0;
    const bool hasRange = IsNumberType(field.type) && attributes.FindDouble(form::kAttrMin, &low) == B_OK
        && attributes.FindDouble(form::kAttrMax, &high) == B_OK && low <= high;
    double number = 0;
    const bool isInteger = IsIntegerType(field.type);
    if (hasRange && detail::ParseDouble(text, &number) && number >= low && number <= high
            && (kind == form::kKindSlider || kind == form::kKindSpinner || (kind.empty() && !hasChoices))) {
        double step = attributes.GetDouble(form::kAttrStep, isInteger ? 1.0 : ((high - low) >= 10 ? 1.0 : 0.1));
        if (isInteger)
            step = std::max(1.0, floor(step + 0.5));
        else if (step <= 0)
            step = 0.1;
        const int32 decimals = isInteger ? 0 : DecimalsOf(step);
        const double positions = floor((high - low) / step + 0.5);

        BMessage* changed = new BMessage(kMsgNumber);
        changed->AddString("path", path.c_str());
        if (kind == form::kKindSlider && positions >= 1 && positions <= 100000) {
            ValueSlider* slider = new ValueSlider(path.c_str(), changed, low, step, (int32)positions, decimals);
            slider->SetNumber(number);
            slider->SetEnabled(fEditable);
            // (the ends of the track and the value above the thumb at the ends say "None" or "All", if the schema has texts for them, else the numbers)
            const char* minLabel = NULL;
            const char* maxLabel = NULL;
            attributes.FindString(form::kAttrMinLabel, &minLabel);
            attributes.FindString(form::kAttrMaxLabel, &maxLabel);
            slider->SetLimitLabels(minLabel != NULL && minLabel[0] != '\0' ? minLabel : detail::NumberText(low).c_str(),
                maxLabel != NULL && maxLabel[0] != '\0' ? maxLabel : detail::NumberText(high).c_str());
            slider->SetEndTexts(minLabel, maxLabel);
            slider->SetHashMarks(B_HASH_MARKS_BOTTOM);
            slider->SetHashMarkCount((int32)std::min(positions, 10.0) + 1);
            slider->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 20, B_SIZE_UNSET));
            if (help != NULL)
                slider->SetToolTip(help);
            BStringView* name = new BStringView("sen:label", label.c_str());
            name->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
            layout->AddView(name, 0, *row);
            layout->AddView(slider, 1, *row);
            (*row)++;
            return;
        }
        // (a spinner for the integers that a BSpinner holds, which are 32 bit)
        if (!isInteger || (low >= -2147483648.0 && high <= 2147483647.0)) {
            BAbstractSpinner* spinner;
            // (no label of its own: the label stands in the first column like the others, and the spinner in a line of its own that is as wide as the numbers need,
            // at the left of the column, so that it does not grow with the window)
            if (isInteger) {
                BSpinner* whole = new BSpinner(path.c_str(), "", changed);
                whole->SetRange((int32)low, (int32)high);
                whole->SetValue((int32)number);
                spinner = whole;
            } else {
                BDecimalSpinner* decimal = new BDecimalSpinner(path.c_str(), "", changed);
                decimal->SetRange(low, high);
                decimal->SetStep(step);
                decimal->SetPrecision((uint32)decimals);
                decimal->SetValue(number);
                spinner = decimal;
            }
            spinner->SetEnabled(fEditable);
            // (the arrows up and down of the system's spinner, not a plus and a minus)
            spinner->SetButtonStyle(SPINNER_BUTTON_VERTICAL_ARROWS);
            if (help != NULL)
                spinner->SetToolTip(help);
            const float digits = std::max<float>(6, std::max(detail::NumberText(low).size(), detail::NumberText(high).size()) + 2);
            spinner->SetExplicitMaxSize(BSize(be_plain_font->StringWidth("0") * digits + 3 * be_plain_font->Size() + 16, B_SIZE_UNSET));
            BGroupView* holder = new BGroupView(B_HORIZONTAL, 0);
            holder->GroupLayout()->SetInsets(0, 0, 0, 0);
            holder->GroupLayout()->AddView(spinner);
            holder->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
            holder->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
            BStringView* spinnerLabel = new BStringView("sen:label", label.c_str());
            spinnerLabel->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
            layout->AddView(spinnerLabel, 0, *row);
            layout->AddView(holder, 1, *row);
            (*row)++;
            return;
        }
        delete changed;
    }

    // the choices as radio buttons
    if (hasChoices && kind == form::kKindRadio) {
        BGroupView* group = new BGroupView(path.c_str(), B_VERTICAL, 0);
        for (int32 i = 0; i < choiceCount; i++) {
            const char* value = attributes.GetString(form::kAttrChoices, i, "");
            if (strcmp(value, form::kChoiceSeparator) == 0)
                continue;
            const char* shownAs = attributes.GetString(form::kAttrChoiceLabels, i, value);
            BMessage* chosen = new BMessage(kMsgChoice);
            chosen->AddString("path", path.c_str());
            chosen->AddString("value", value);
            BRadioButton* button = new BRadioButton("sen:radio", shownAs, chosen);
            button->SetValue(text == value ? B_CONTROL_ON : B_CONTROL_OFF);
            button->SetEnabled(fEditable);
            group->GroupLayout()->AddView(button);
        }
        if (help != NULL)
            group->SetToolTip(help);
        BStringView* name = new BStringView("sen:label", label.c_str());
        name->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
        layout->AddView(name, 0, *row);
        layout->AddView(group, 1, *row);
        (*row)++;
        return;
    }

    // a choice of the schema: a menu (a `popup` is a text field with a list that follows the text)
    if (hasChoices && kind != form::kKindPopup) {
        BPopUpMenu* menu = new BPopUpMenu(path.c_str());
        menu->SetRadioMode(true);
        menu->SetLabelFromMarked(true);
        bool found = false;
        for (int32 i = 0; i < choiceCount; i++) {
            const char* value = attributes.GetString(form::kAttrChoices, i, "");
            // a choice "-" is a line between the choices (the presets and the choice of one's own)
            if (strcmp(value, form::kChoiceSeparator) == 0) {
                menu->AddSeparatorItem();
                continue;
            }
            const char* shownAs = attributes.GetString(form::kAttrChoiceLabels, i, value);
            BMessage* chosen = new BMessage(kMsgChoice);
            chosen->AddString("path", path.c_str());
            chosen->AddString("value", value);
            BMenuItem* item = new BMenuItem(shownAs, chosen);
            if (text == value) {
                item->SetMarked(true);
                found = true;
            }
            menu->AddItem(item);
        }
        if (!found) {
            // the value is none of the choices: shown, and kept until another is chosen
            BMenuItem* item = new BMenuItem(text.c_str(), NULL);
            item->SetEnabled(false);
            item->SetMarked(true);
            menu->AddItem(item, 0);
        }
        // buttons that the schema puts beside the menu (the one that opens the file that is chosen) stand at its right
        const std::vector<BButton*> besideMenu = _BesideButtons(node, key, field.name);
        // (a menu field with buttons has no label of its own: its label and its menu are one view, which cannot be in two places)
        BMenuField* menuField = new BMenuField(path.c_str(), besideMenu.empty() ? label.c_str() : NULL, menu);
        menuField->SetEnabled(fEditable);
        if (help != NULL)
            menuField->SetToolTip(help);
        if (besideMenu.empty()) {
            BLayoutItem* menuLabel = menuField->CreateLabelLayoutItem();
            BLayoutItem* menuBar = menuField->CreateMenuBarLayoutItem();
            // (the menu takes the width of its column: the window can be made wider, and the controls follow)
            menuBar->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
            menuBar->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_UNSET));
            layout->AddItem(menuLabel, 0, *row);
            layout->AddItem(menuBar, 1, *row);
        } else {
            BStringView* fieldLabel = new BStringView("sen:label", label.c_str());
            fieldLabel->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
            menuField->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
            BGroupView* cell = new BGroupView(B_HORIZONTAL, B_USE_DEFAULT_SPACING);
            cell->GroupLayout()->SetInsets(0, 0, 0, 0);
            cell->GroupLayout()->AddView(menuField);
            for (BButton* button : besideMenu)
                cell->GroupLayout()->AddView(button);
            cell->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
            layout->AddView(fieldLabel, 0, *row);
            layout->AddView(cell, 1, *row);
        }
        (*row)++;
        return;
    }

    BMessage* kept = new BMessage(kMsgText);
    kept->AddString("path", path.c_str());
    // a password field is made as the E-mail preferences make theirs: HideTyping() first, because it empties the field, then the text, which shows as bullets
    const bool secret = kind == form::kKindSecret;
    // buttons that stand at the end of the line of the field (a revert button): the field has no label of its own then, and field and buttons are in a group in the column of the controls
    const std::vector<BButton*> besideField = _BesideButtons(node, key, field.name);
    if (!besideField.empty()) {
        delete kept;
        BTextControl* plain = _PlainTextControl(path, text, secret, help);
        BGroupView* cell = new BGroupView(B_HORIZONTAL, B_USE_DEFAULT_SPACING);
        cell->GroupLayout()->SetInsets(0, 0, 0, 0);
        cell->GroupLayout()->AddView(plain);
        for (BButton* button : besideField)
            cell->GroupLayout()->AddView(button);
        cell->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
        BStringView* fieldLabel = new BStringView("sen:label", label.c_str());
        fieldLabel->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
        layout->AddView(fieldLabel, 0, *row);
        layout->AddView(cell, 1, *row);
        fTextPaths.push_back(path);
        (*row)++;
        return;
    }
    BTextControl* textControl = new BTextControl(path.c_str(), label.c_str(), secret ? "" : text.c_str(), kept);
    // a field is wide enough to edit in
    textControl->TextView()->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 20, B_SIZE_UNSET));
    textControl->TextView()->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    if (secret) {
        textControl->TextView()->HideTyping(true);
        textControl->SetText(text.c_str());
    }
    textControl->SetEnabled(fEditable);
    if (help != NULL)
        textControl->SetToolTip(help);
    if (kind == form::kKindPopup && hasChoices) {
        Popup popup;
        popup.path = path;
        for (int32 i = 0; i < choiceCount; i++)
            popup.values.push_back(attributes.GetString(form::kAttrChoices, i, ""));
        popup.allowCustom = attributes.GetBool(form::kAttrAllowCustom, true);
        popup.allowMultiple = attributes.GetBool(form::kAttrAllowMultiple, false);
        popup.control = textControl;
        fPopups.push_back(popup);
    }
    BLayoutItem* textLabel = textControl->CreateLabelLayoutItem();
    BLayoutItem* textItem = textControl->CreateTextViewLayoutItem();
    textItem->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_UNSET));
    layout->AddItem(textLabel, 0, *row);
    layout->AddItem(textItem, 1, *row);
    (*row)++;
    fTextPaths.push_back(path);
}


// A text field with no label of its own (the label stands in the column of the labels, or is the check box before it).
BTextControl* ShojiMessageView::_PlainTextControl(const std::string& path, const std::string& text, bool secret, const char* help)
{
    BMessage* kept = new BMessage(kMsgText);
    kept->AddString("path", path.c_str());
    BTextControl* control = new BTextControl(path.c_str(), "", secret ? "" : text.c_str(), kept);
    control->TextView()->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 20, B_SIZE_UNSET));
    control->TextView()->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    if (secret) {
        control->TextView()->HideTyping(true);
        control->SetText(text.c_str());
        control->SetModificationMessage(new BMessage(kMsgTyping));
    }
    control->SetEnabled(fEditable);
    if (help != NULL)
        control->SetToolTip(help);
    return control;
}


// The lists that follow the text of the `popup` fields: made when the pane is in the window (the list attaches to the text view, which needs it).
void ShojiMessageView::_AttachPopups()
{
    if (Window() == NULL)
        return;
    for (const Popup& popup : fPopups) {
        if (popup.control == NULL || popup.control->Window() == NULL)
            continue;
        BMessage* chosen = new BMessage(kMsgPopup);
        chosen->AddString("path", popup.path.c_str());
        sen::FilterPopUpMenu* menu = new sen::FilterPopUpMenu(popup.path.c_str(), chosen);
        menu->SetValues(popup.values);
        menu->SetAllowCustom(popup.allowCustom);
        menu->SetAllowMultiple(popup.allowMultiple);
        menu->SetTargetForChoice(this);
        menu->AttachTo(popup.control->TextView());
        fFilterMenus.push_back(menu);
    }
}


// (the lists end while the text fields that they follow are still there)
void ShojiMessageView::_DeletePopups()
{
    for (sen::FilterPopUpMenu* menu : fFilterMenus)
        delete menu;
    fFilterMenus.clear();
}


// The buttons of the schema that stand beside a field: pressing one asks the owner (or, if it listens to an update, answers its master).
std::vector<BButton*> ShojiMessageView::_BesideButtons(const std::string& node, const std::string& key, const std::string& partner)
{
    std::vector<BButton*> buttons;
    std::map<std::string, std::vector<std::string> >::const_iterator found = fBeside.find(partner);
    if (found == fBeside.end())
        return buttons;
    for (const std::string& name : found->second) {
        const BMessage attributes = _SchemaOf(ChildPath(key, name));
        const std::string path = ChildPath(node, name);
        BMessage* pressed = new BMessage(kMsgAction);
        pressed->AddString("path", path.c_str());
        BButton* button = new BButton(path.c_str(), _LabelOf(attributes, name).c_str(), pressed);
        button->SetEnabled(fEditable);
        const char* help = NULL;
        if (attributes.FindString(form::kAttrHelp, &help) == B_OK)
            button->SetToolTip(help);
        SetIconOfType(button, attributes);
        // (a plus or a minus is as wide as it is high)
        const std::string text = button->Label();
        if (text == "+" || text == "\xE2\x88\x92") {
            const float side = ceilf(button->PreferredSize().height);
            button->SetExplicitMinSize(BSize(side, side));
            button->SetExplicitMaxSize(BSize(side, side));
            button->SetExplicitPreferredSize(BSize(side, side));
        }
        if (attributes.HasString(form::kAttrRowOf))
            fRowButtons.push_back(path);
        buttons.push_back(button);
    }
    return buttons;
}


void ShojiMessageView::_UpdateRowButtons()
{
    for (const std::string& path : fRowButtons) {
        if (BControl* button = dynamic_cast<BControl*>(ControlFor(path.c_str())))
            button->SetEnabled(fEditable && !_RowActionPath(path).empty());
    }
}


void ShojiMessageView::_SelectNewRow(ShojiTableControl* control, const std::string& tablePath)
{
    std::map<std::string, int32>::iterator asked = fNewRow.find(tablePath);
    if (asked == fNewRow.end() || control->CountRows() <= asked->second)
        return;
    control->SelectRow(asked->second);
    fNewRow.erase(asked);
}


void ShojiMessageView::_OpenPreview(const std::string& button)
{
    fPreviewButton = button;
    if (!fPreview.IsValid() && Window() != NULL) {
        // (beside the window that has the form, if the screen has the room)
        const BRect screen = BScreen(Window()).Frame();
        const BRect frame = Window()->Frame();
        const float width = be_plain_font->StringWidth("M") * 34;
        const float height = std::min(screen.Height() * 0.7f, width * 1.2f);
        float left = frame.right + 12;
        if (left + width > screen.right - 8)
            left = std::max(screen.left + 8, screen.right - width - 8);
        const float top = std::max(screen.top + 30, frame.top);
        ShojiPreviewWindow* window = new ShojiPreviewWindow(BRect(left, top, left + width, top + height));
        fPreview = BMessenger(window);
        window->Show();
        // (the form can be hidden without being told: looked at from time to time)
        SetFlags(Flags() | B_PULSE_NEEDED);
        if (Window()->PulseRate() == 0)
            Window()->SetPulseRate(500000);
    }
    _UpdatePreview();
}


void ShojiMessageView::_UpdatePreview()
{
    if (!fPreview.IsValid())
        return;
    const BMessage attributes = _SchemaOf(_SchemaKey(fPreviewButton));
    const size_t dot = fPreviewButton.rfind('.');
    const std::string node = dot == std::string::npos ? std::string() : fPreviewButton.substr(0, dot);
    const std::string name = attributes.GetString(form::kAttrRowOf, "");
    ShojiTableControl* control = name.empty() || node != fNode ? NULL : dynamic_cast<ShojiTableControl*>(ControlFor(ChildPath(node, name).c_str()));
    if (control == NULL) {
        _ClosePreview();
        return;
    }
    const int32 row = control->SelectedRow();
    BMessage message, each;
    if (row < 0 || !NodeIn(fWorking, node, &message) || message.FindMessage(name.c_str(), row, &each) != B_OK)
        return;
    auto part = [&each, &attributes](const char* attribute) {
        BMessage found;
        const char* field = attributes.GetString(attribute, "");
        return std::string(field[0] != '\0' && each.FindMessage(field, &found) == B_OK ? found.GetString(form::kUpdateValue, "") : "");
    };
    // (the row is named by the first of its cells that is not a check box)
    BString title(B_TRANSLATE("Preview"));
    for (int32 column = 0; column < control->CountColumns(); column++) {
        const ShojiTableControl::Cell* cell = control->CellAt(row, column);
        if (cell == NULL || cell->kind == ShojiTableControl::kBool || cell->text.empty())
            continue;
        title = B_TRANSLATE("Preview of %name%");
        title.ReplaceFirst("%name%", cell->text.c_str());
        break;
    }
    BMessage show(ShojiPreviewWindow::kMsgShow);
    show.AddString("title", title);
    show.AddString("text", part(form::kAttrPreviewText).c_str());
    show.AddString("font", part(form::kAttrPreviewFont).c_str());
    show.AddString("color", part(form::kAttrPreviewColor).c_str());
    fPreview.SendMessage(&show);
}


void ShojiMessageView::_ClosePreview()
{
    if (fPreview.IsValid())
        fPreview.SendMessage(B_QUIT_REQUESTED);
    fPreview = BMessenger();
}


void ShojiMessageView::Pulse()
{
    if (IsHidden())
        _ClosePreview();
}


// A message that is shown as a table: a label and the table, over the whole width of the pane.
void ShojiMessageView::_AddTable(BGridView* pane, int32* row, const std::string& node, const std::string& key, const std::string& name, const std::string& kind)
{
    BGridLayout* layout = pane->GridLayout();
    const BMessage attributes = _SchemaOf(ChildPath(key, name));
    const std::string label = _LabelOf(attributes, name);
    const char* help = NULL;
    attributes.FindString(form::kAttrHelp, &help);

    Table entry;
    entry.path = ChildPath(node, name);
    entry.node = node;
    entry.name = name;
    entry.kind = kind;
    entry.command = form::UpdateCommand(attributes.GetString(form::kAttrUpdateMsg, ""));

    ShojiTableControl* table = new ShojiTableControl(entry.path.c_str());
    table->SetMessage(new BMessage(kMsgTable));
    table->SetSelectionMessage(new BMessage(kMsgRow));
    if (attributes.HasString(form::kAttrInvoke))
        table->SetInvocationMessage(new BMessage(kMsgInvoke));
    // (Insert, Delete and the context menu press the buttons that add and remove rows)
    auto rowCommand = [&](const char* attribute) -> BMessage* {
        const char* button = attributes.GetString(attribute, "");
        if (button[0] == '\0')
            return NULL;
        BMessage* message = new BMessage(kMsgAction);
        message->AddString("path", ChildPath(node, button).c_str());
        return message;
    };
    table->SetRowCommands(rowCommand(form::kAttrNewButton), rowCommand(form::kAttrDeleteButton));
    const char* newButton = attributes.GetString(form::kAttrNewButton, "");
    if (newButton[0] != '\0')
        fNewButtons[ChildPath(node, newButton)] = entry.path;
    table->SetEditable(fEditable);
    table->SetReorderable(kind == "table" && attributes.GetBool(form::kAttrReorderable, false));
    std::map<std::string, std::vector<float> >::const_iterator widths = fTableWidths.find(entry.path);
    if (widths != fTableWidths.end())
        table->SetUserWidths(widths->second);
    if (help != NULL)
        table->SetToolTip(help);
    fTables.push_back(entry);
    // (a table that has a command tells its updates to the change handler of the form)
    if (entry.command != 0)
        table->StartWatching(fChange, entry.command);
    _FillTable(table, entry);
    // (the row that was selected before the form was made again)
    std::map<std::string, int32>::const_iterator kept = fTableSelection.find(entry.path);
    if (kept != fTableSelection.end() && kept->second >= 0 && kept->second < table->CountRows())
        table->SelectRow(kept->second);
    else if (attributes.GetBool(form::kAttrSelectFirst, false) && table->CountRows() > 0)
        table->SelectRow(0);
    _SelectNewRow(table, entry.path);

    BStringView* title = new BStringView("sen:label", label.c_str());
    title->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_TOP));
    const std::vector<BButton*> beside = _BesideButtons(node, key, name);
    if (beside.empty()) {
        layout->AddView(title, 0, *row, 2, 1);
    } else {
        // the title and then the buttons, which stand below the controls above (the title is given the width of the labels, see _FillPane)
        title->SetExplicitAlignment(BAlignment(B_ALIGN_LEFT, B_ALIGN_VERTICAL_CENTER));
        BGroupView* line = new BGroupView(B_HORIZONTAL, B_USE_DEFAULT_SPACING);
        line->GroupLayout()->SetInsets(0, 0, 0, 0);
        line->GroupLayout()->AddView(title);
        fTableTitles.push_back(title);
        for (BButton* button : beside)
            line->GroupLayout()->AddView(button);
        line->GroupLayout()->AddItem(BSpaceLayoutItem::CreateGlue());
        line->SetExplicitAlignment(BAlignment(B_ALIGN_USE_FULL_WIDTH, B_ALIGN_VERTICAL_CENTER));
        layout->AddView(line, 0, *row, 2, 1);
    }
    (*row)++;
    layout->AddView(table, 0, *row, 2, 1);
    (*row)++;
}


// The columns and the rows of a table from the working copy. `table`: a row for each message of the array, a column for each field that they have (the order and the
// label of the column are those of the schema of the field: `programs.level`). `properties`: a row for each field of the message, the name and the value.
// A cell takes its kind from the value and the schema of its field: a check box for a bool, a menu if the schema gives choices, else a text; `readonly` in the schema makes a
// cell that only shows; `enabled_when` is read in the message of the row, so that a cell can wait for another of its row.
void ShojiMessageView::_FillTable(ShojiTableControl* control, const Table& table)
{
    BMessage message;
    if (!NodeIn(fWorking, table.node, &message))
        return;
    const std::string nodeKey = table.node.empty() ? std::string() : _SchemaKey(table.node);
    const std::string tableKey = ChildPath(nodeKey, table.name);
    const BMessage tableAttributes = _SchemaOf(tableKey);
    const FieldInfo info = detail::InfoOf(message);
    type_code type = 0;
    int32 count = 0;
    message.GetInfo(table.name.c_str(), &type, &count);

    // the cell of a field of a message (`ownerPath` is the path of the message)
    auto cellFor = [this, &tableKey](const BMessage& owner, const std::string& ownerPath, const std::string& field) {
        ShojiTableControl::Cell cell;
        const BMessage attributes = _SchemaOf(ChildPath(tableKey, field));
        type_code have = 0;
        int32 values = 0;
        if (owner.GetInfo(field.c_str(), &have, &values) != B_OK)
            return cell;
        if (!detail::IsText(have)) {
            cell.text = std::string("(") + TypeName(have) + ")";
            return cell;
        }
        if (values != 1) {
            cell.text = "(" + std::to_string(values) + " values)";
            return cell;
        }
        const std::string segment = SegmentFor(field, 0, 1, detail::InfoOf(owner));
        std::string text;
        if (segment.empty() || GetText(owner, EscapeSegment(segment), &text) != B_OK) {
            cell.text = "(not editable here)";
            return cell;
        }
        cell.path = ChildPath(ownerPath, segment);
        cell.text = text;
        cell.editable = !attributes.GetBool(form::kAttrReadOnly, false);
        // (a spinner before the text while the row is busy: the schema names the field of the row that says so)
        const char* busyField = NULL;
        if (attributes.FindString(form::kAttrBusyField, &busyField) == B_OK && busyField != NULL)
            cell.busy = owner.GetBool(busyField, false);
        const char* rule = NULL;
        if (attributes.FindString(form::kAttrEnabledWhen, &rule) == B_OK && rule != NULL)
            cell.enabled = ConditionHolds(rule, owner);
        // (the state of the row that the cell tells: the icon before the text, and the longer text as its tool tip)
        const char* stateField = NULL;
        if (attributes.FindString(form::kAttrStateField, &stateField) == B_OK && stateField != NULL)
            GetText(owner, EscapeSegment(stateField), &cell.state);
        const char* detailField = NULL;
        if (attributes.FindString(form::kAttrDetailField, &detailField) == B_OK && detailField != NULL)
            GetText(owner, EscapeSegment(detailField), &cell.detail);

        type_code choicesType = 0;
        int32 choiceCount = 0;
        if (strcmp(attributes.GetString(form::kAttrKind, ""), form::kKindLink) == 0) {
            cell.kind = ShojiTableControl::kLink;
            cell.editable = false;
            cell.action = attributes.GetBool(form::kAttrAction, false);
            cell.detail = cell.action ? std::string(attributes.GetString(form::kAttrHelp, "")) : text;
        } else if (have == B_BOOL_TYPE) {
            cell.kind = ShojiTableControl::kBool;
        } else if (attributes.GetInfo(form::kAttrChoices, &choicesType, &choiceCount) == B_OK && choicesType == B_STRING_TYPE && choiceCount > 0) {
            cell.kind = ShojiTableControl::kChoice;
            for (int32 i = 0; i < choiceCount; i++) {
                const char* value = attributes.GetString(form::kAttrChoices, i, "");
                if (strcmp(value, form::kChoiceSeparator) == 0)
                    continue;
                cell.choices.push_back(ShojiTableControl::Choice{value, attributes.GetString(form::kAttrChoiceLabels, i, value)});
            }
        }
        return cell;
    };

    // the fields of a message that a table shows, in the order of the schema (else of the message)
    auto fieldsOf = [this, &tableKey](const BMessage& owner, std::vector<std::string>* names) {
        char* name = NULL;
        type_code have = 0;
        for (int32 i = 0; owner.GetInfo(B_ANY_TYPE, i, &name, &have, NULL) == B_OK; i++) {
            if (have == B_MESSAGE_TYPE || _SchemaOf(ChildPath(tableKey, name)).GetBool(form::kAttrHidden, false))
                continue;
            if (std::find(names->begin(), names->end(), name) == names->end())
                names->push_back(name);
        }
    };
    auto sortByOrder = [this, &tableKey](std::vector<std::string>* names) {
        std::vector<std::pair<double, std::string> > ordered;
        for (size_t i = 0; i < names->size(); i++)
            ordered.push_back(std::make_pair((double)_SchemaOf(ChildPath(tableKey, (*names)[i])).GetInt32(form::kAttrOrder, (int32)i), (*names)[i]));
        std::stable_sort(ordered.begin(), ordered.end(), [](const std::pair<double, std::string>& a, const std::pair<double, std::string>& b) { return a.first < b.first; });
        for (size_t i = 0; i < names->size(); i++)
            (*names)[i] = ordered[i].second;
    };

    std::vector<std::string> labels;
    std::vector<ShojiTableControl::Row> rows;

    if (table.kind == form::kKindProperties) {
        labels.push_back(tableAttributes.GetString(form::kAttrColumnLabels, 0, "Name"));
        labels.push_back(tableAttributes.GetString(form::kAttrColumnLabels, 1, "Value"));
        BMessage nested;
        const std::string segment = SegmentFor(table.name, 0, (size_t)count, info);
        if (count == 1 && !segment.empty() && message.FindMessage(table.name.c_str(), 0, &nested) == B_OK) {
            const std::string ownerPath = ChildPath(table.node, segment);
            std::vector<std::string> names;
            fieldsOf(nested, &names);
            sortByOrder(&names);
            for (const std::string& field : names) {
                ShojiTableControl::Row row;
                ShojiTableControl::Cell name;
                name.text = _LabelOf(_SchemaOf(ChildPath(tableKey, field)), field);
                row.push_back(name);
                row.push_back(cellFor(nested, ownerPath, field));
                rows.push_back(row);
            }
        }
    } else {
        std::vector<std::string> names;
        for (int32 i = 0; i < count; i++) {
            BMessage each;
            if (message.FindMessage(table.name.c_str(), i, &each) == B_OK)
                fieldsOf(each, &names);
        }
        if (names.empty()) {
            // (no rows: the columns are those that the schema names under the table, `programs.name`, and are not hidden)
            for (const std::pair<const std::string, BMessage>& entry : fAttributes) {
                if (entry.first.compare(0, tableKey.size() + 1, tableKey + ".") != 0)
                    continue;
                const std::string column = entry.first.substr(tableKey.size() + 1);
                if (!column.empty() && column.find('.') == std::string::npos && !entry.second.GetBool(form::kAttrHidden, false))
                    names.push_back(column);
            }
        }
        sortByOrder(&names);
        for (const std::string& field : names)
            labels.push_back(_LabelOf(_SchemaOf(ChildPath(tableKey, field)), field));

        for (int32 i = 0; i < count; i++) {
            // a row whose message cannot be named cannot be edited: it is not shown
            const std::string segment = SegmentFor(table.name, (size_t)i, (size_t)count, info);
            BMessage each;
            if (segment.empty() || message.FindMessage(table.name.c_str(), i, &each) != B_OK)
                continue;
            const std::string ownerPath = ChildPath(table.node, segment);
            ShojiTableControl::Row row;
            for (const std::string& field : names)
                row.push_back(cellFor(each, ownerPath, field));
            rows.push_back(row);
        }
    }

    control->SetColumns(labels);
    control->SetRows(rows);
}


void ShojiMessageView::_RefreshTables(const std::string& path)
{
    const std::vector<Table> tables = fTables;
    for (const Table& table : tables) {
        if (!path.empty() && !InTable(path, table.path))
            continue;
        ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(table.path.c_str()));
        if (control != NULL) {
            _FillTable(control, table);
            _SelectNewRow(control, table.path);
        }
    }
    _PublishAll();
}


void ShojiMessageView::_RegisterBindings()
{
    fBindings.clear();
    const std::string key = fNode.empty() ? std::string() : _SchemaKey(fNode);
    const std::vector<Known>& known = fKnown[fNode];
    for (size_t i = 0; i < known.size(); i++) {
        const BMessage attributes = _SchemaOf(ChildPath(key, known[i].name));
        Binding binding;
        binding.command = form::UpdateCommand(attributes.GetString(form::kAttrBindToUpdateMsg, ""));
        if (binding.command == 0)
            continue;
        binding.path = ChildPath(fNode, known[i].name);
        binding.fieldId = attributes.GetString(form::kAttrFieldId, known[i].name.c_str());
        fBindings.push_back(binding);
    }
}


bool ShojiMessageView::_IsBound(const std::string& path) const
{
    for (const Binding& binding : fBindings) {
        if (binding.path == path)
            return true;
    }
    return false;
}


// A table tells its observers what it holds for the controls that listen to its command: the fields of the selected row that are messages (a part for each control: its field id is their name).
// The table does not know who listens, and what the controls are; the notice says where the answers go.
void ShojiMessageView::_PublishUpdate(const std::string& tablePath)
{
    for (const Table& table : fTables) {
        if (table.path != tablePath || table.command == 0)
            continue;
        BMessage update(table.command);
        update.AddMessenger(form::kUpdateReplyTo, BMessenger(this));
        ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(table.path.c_str()));
        BMessage message;
        type_code type = 0;
        int32 count = 0;
        const int32 row = control != NULL ? control->SelectedRow() : -1;
        if (row >= 0 && NodeIn(fWorking, table.node, &message) && message.GetInfo(table.name.c_str(), &type, &count) == B_OK && row < count) {
            BMessage each;
            if (message.FindMessage(table.name.c_str(), row, &each) == B_OK) {
                char* name = NULL;
                type_code have = 0;
                for (int32 i = 0; each.GetInfo(B_MESSAGE_TYPE, i, &name, &have) == B_OK; i++) {
                    BMessage part;
                    if (each.FindMessage(name, &part) == B_OK)
                        update.AddMessage(name, &part);
                }
            }
        }
        if (control != NULL && fChange != NULL && fChange->Looper() != NULL)
            control->SendNotices(table.command, &update);
        else
            _ApplyUpdates(table.command, update);       // (a form that is in no window yet: nobody is told, so it is done here)
        return;
    }
}


void ShojiMessageView::_PublishAll()
{
    const std::vector<Table> tables = fTables;
    for (const Table& table : tables) {
        if (table.command != 0)
            _PublishUpdate(table.path);
    }
    _UpdateRowButtons();
    _UpdatePreview();
}


void ShojiMessageView::_ApplyNotice(const BMessage& notice)
{
    _ApplyUpdates((uint32)notice.GetInt32(B_OBSERVE_WHAT_CHANGE, 0), notice);
}


void ShojiMessageView::_ApplyUpdates(uint32 command, const BMessage& update)
{
    BMessenger replyTo;
    update.FindMessenger(form::kUpdateReplyTo, &replyTo);
    for (Binding& binding : fBindings) {
        if (binding.command != command)
            continue;
        BMessage part;
        const bool has = update.FindMessage(binding.fieldId.c_str(), &part) == B_OK;
        binding.haveSource = has && replyTo.IsValid();
        binding.reply = has ? replyTo : BMessenger();
        binding.last = has ? part : BMessage();
        _ApplyUpdate(binding.path, has ? &part : NULL);
    }
}


void ShojiMessageView::_ApplyUpdate(const std::string& path, const BMessage* part)
{
    BView* control = ControlFor(path.c_str());
    if (control == NULL)
        return;
    bool enabled = part != NULL && part->GetBool(form::kUpdateEnabled, true) && fEditable;
    std::string text;
    if (part != NULL)
        GetText(*part, form::kUpdateValue, &text);
    if (dynamic_cast<BButton*>(control) != NULL) {
        std::string address;
        if (part != NULL && part->HasString(form::kUpdateUrl)) {
            // a link button: it can be pressed while there is an address to go to
            enabled = enabled && GetText(*part, form::kUpdateUrl, &address) == B_OK && !address.empty();
        } else {
            // a revert button: there is something to revert while the value is not the default
            std::string standard;
            enabled = enabled && part != NULL && GetText(*part, form::kUpdateDefault, &standard) == B_OK && standard != text;
        }
    } else {
        _SetControlText(control, text);
    }
    if (BControl* each = dynamic_cast<BControl*>(control))
        each->SetEnabled(enabled);
    else if (BMenuField* menuField = dynamic_cast<BMenuField*>(control))
        menuField->SetEnabled(enabled);
    else if (ShojiFontControl* font = dynamic_cast<ShojiFontControl*>(control))
        font->SetEnabled(enabled);
}


// The user changed a bound control: it tells the master of the last update (the messenger that came with it), with the new value in its part (of the type that it got), and does nothing else.
// The master changes itself from that, and tells its observers again.
void ShojiMessageView::_Answer(const std::string& path, const std::string& text)
{
    for (const Binding& binding : fBindings) {
        if (binding.path != path)
            continue;
        if (!fEditable || !binding.haveSource) {
            _PublishAll();
            return;
        }
        BMessage part(binding.last);
        part.RemoveName(form::kUpdateEnabled);
        part.RemoveName(form::kUpdateDefault);
        if (SetText(&part, form::kUpdateValue, text) != B_OK) {
            part.MakeEmpty();
            part.AddString(form::kUpdateValue, text.c_str());
        }
        BMessage answer(form::kUpdated);
        answer.AddInt32(form::kUpdateCommand, (int32)binding.command);
        answer.AddMessage(binding.fieldId.c_str(), &part);
        if (binding.reply.SendMessage(&answer) != B_OK)
            _PublishAll();
        return;
    }
}


// A link button (its update has an address): the address opens in the application that the user has for it. @return false if the button is no link button (it is a revert button)
bool ShojiMessageView::_OpenUrlOf(const std::string& path)
{
    for (const Binding& binding : fBindings) {
        if (binding.path != path)
            continue;
        if (!binding.last.HasString(form::kUpdateUrl))
            return false;
        std::string address;
        if (GetText(binding.last, form::kUpdateUrl, &address) == B_OK && !address.empty()) {
            BUrl url(address.c_str(), true);
            if (url.IsValid())
                url.OpenWithPreferredApplication();
        }
        return true;
    }
    return false;
}


void ShojiMessageView::_AnswerDefault(const std::string& path)
{
    for (const Binding& binding : fBindings) {
        if (binding.path != path)
            continue;
        std::string standard;
        if (binding.haveSource && GetText(binding.last, form::kUpdateDefault, &standard) == B_OK)
            _Answer(path, standard);
        return;
    }
}


// The path that a pressed button is told with: its own, or (schema `row_of`) that of the selected row of the table and its name; empty if no row is selected.
std::string ShojiMessageView::_RowActionPath(const std::string& path)
{
    const BMessage attributes = _SchemaOf(_SchemaKey(path));
    const char* rowOf;
    if (attributes.FindString(form::kAttrRowOf, &rowOf) != B_OK)
        return path;
    const size_t dot = path.rfind('.');
    const std::string node = dot == std::string::npos ? std::string() : path.substr(0, dot);
    const std::string name = dot == std::string::npos ? path : path.substr(dot + 1);
    ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(ChildPath(node, rowOf).c_str()));
    const int32 row = control != NULL ? control->SelectedRow() : -1;
    BMessage message;
    type_code type = 0;
    int32 count = 0;
    if (row < 0 || !NodeIn(fWorking, node, &message) || message.GetInfo(rowOf, &type, &count) != B_OK || row >= count)
        return std::string();
    const std::string segment = SegmentFor(rowOf, (size_t)row, (size_t)count, detail::InfoOf(message));
    return segment.empty() ? std::string() : ChildPath(ChildPath(node, segment), name);
}


// What is to be asked before a button with `confirm_text` is pressed: what the selected row has there; empty: nothing.
std::string ShojiMessageView::_QuestionOf(const std::string& path)
{
    const BMessage attributes = _SchemaOf(_SchemaKey(path));
    const char* field = attributes.GetString(form::kAttrConfirmText, "");
    const char* rowOf = attributes.GetString(form::kAttrRowOf, "");
    if (field[0] == '\0' || rowOf[0] == '\0')
        return std::string();
    const size_t dot = path.rfind('.');
    const std::string node = dot == std::string::npos ? std::string() : path.substr(0, dot);
    ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(ChildPath(node, rowOf).c_str()));
    const int32 row = control != NULL ? control->SelectedRow() : -1;
    BMessage message, each, part;
    if (row < 0 || !NodeIn(fWorking, node, &message) || message.FindMessage(rowOf, row, &each) != B_OK || each.FindMessage(field, &part) != B_OK)
        return std::string();
    return part.GetString(form::kUpdateValue, "");
}


// The question does not block the window: the press comes again with the answer (`which`; the second button is the one that was pressed).
void ShojiMessageView::_AskFirst(const BMessage& press, const std::string& path, const std::string& acts, const std::string& question)
{
    const std::string label = _SchemaOf(_SchemaKey(path)).GetString(form::kAttrLabel, "");
    BAlert* alert = new BAlert(label.c_str(), question.c_str(), B_TRANSLATE("Cancel"), label.c_str(), NULL, B_WIDTH_AS_USUAL, B_WARNING_ALERT);
    alert->SetShortcut(0, B_ESCAPE);
    BMessage* again = new BMessage(press);
    again->AddBool("asked", true);
    again->AddString("acts", acts.c_str());
    alert->Go(new BInvoker(again, this));
}


// What a table does with an answer: the values go to the field of the row that is selected, into the message of the part, as a change of any cell (checked, put in the working copy, told to the
// owner). The answer does not say which row: that is the table's own state (the details always show the selected row, and the messages of a looper are handled in order).
void ShojiMessageView::_TakeAnswer(const BMessage& answer)
{
    const uint32 command = (uint32)answer.GetInt32(form::kUpdateCommand, 0);
    for (const Table& table : fTables) {
        if (table.command != command || command == 0)
            continue;
        ShojiTableControl* control = dynamic_cast<ShojiTableControl*>(ControlFor(table.path.c_str()));
        const int32 row = control != NULL ? control->SelectedRow() : -1;
        BMessage message;
        type_code type = 0;
        int32 count = 0;
        if (row < 0 || !NodeIn(fWorking, table.node, &message) || message.GetInfo(table.name.c_str(), &type, &count) != B_OK || row >= count)
            return;
        const std::string segment = SegmentFor(table.name, (size_t)row, (size_t)count, detail::InfoOf(message));
        if (segment.empty())
            return;
        const std::string rowPath = ChildPath(table.node, segment);
        char* name = NULL;
        type_code have = 0;
        for (int32 i = 0; answer.GetInfo(B_MESSAGE_TYPE, i, &name, &have) == B_OK; i++) {
            BMessage part;
            if (answer.FindMessage(name, &part) != B_OK)
                continue;
            char* key = NULL;
            type_code kind = 0;
            for (int32 k = 0; part.GetInfo(B_ANY_TYPE, k, &key, &kind) == B_OK; k++) {
                std::string text;
                if (GetText(part, EscapeSegment(key), &text) == B_OK)
                    _ControlChanged(ChildPath(ChildPath(rowPath, name), key), text);
            }
        }
        return;
    }
}


// A value that was typed or chosen: checked against its type and the range of the schema, put into the working copy, and told to the target. What is shown is
// the value as it is stored (007 is 7). A value that does not fit is refused and the control shows the old one.
void ShojiMessageView::_ControlChanged(const std::string& path, const std::string& text)
{
    // a control that listens to a master: what it holds is the master's, so it answers the master instead of changing the form
    if (_IsBound(path)) {
        _Answer(path, text);
        return;
    }
    if (!fEditable) {
        _Show(path);
        return;
    }

    std::string before;
    type_code type = 0;
    size_t count = 0;
    if (GetText(fWorking, path, &before) != B_OK || FieldOf(fWorking, path, &type, &count) != B_OK) {
        _Refuse(path, text, B_BAD_VALUE);
        return;
    }

    // the range, if the schema gives one
    const BMessage attributes = _SchemaOf(_SchemaKey(path));
    double number = 0;
    if (type != B_STRING_TYPE && type != B_BOOL_TYPE && detail::ParseDouble(text, &number)) {
        double limit = 0;
        if ((attributes.FindDouble(form::kAttrMin, &limit) == B_OK && number < limit)
                || (attributes.FindDouble(form::kAttrMax, &limit) == B_OK && number > limit)) {
            _Refuse(path, text, B_BAD_VALUE);
            return;
        }
    }

    BMessage changed(fWorking);
    status_t result = SetText(&changed, path, text);
    if (result != B_OK) {
        _Refuse(path, text, result);
        return;
    }
    fWorking = changed;

    std::string after;
    GetText(fWorking, path, &after);
    _Show(path);
    _UpdateEnabled();
    if (after != before)
        _Changed(path.c_str(), after.c_str());
}


// A list was changed in the list control: all values of the field are set at once.
void ShojiMessageView::_ApplyList(const std::string& node, const std::string& name)
{
    const std::string path = ChildPath(node, name);
    ShojiListControl* list = dynamic_cast<ShojiListControl*>(ControlFor(path.c_str()));
    if (list == NULL)
        return;
    if (!fEditable) {
        _ShowList(node, name);
        return;
    }

    type_code type = 0;
    for (const Known& known : fKnown[node]) {
        if (known.name == name)
            type = known.type;
    }
    const std::string joined = list->ListText().String();
    const std::vector<std::string> texts = sen::list::Split(joined, kListSeparator);

    BMessage changed(fWorking);
    status_t result = SetValues(&changed, node, name, type, texts);
    if (result != B_OK) {
        _Refuse(path, joined, result);
        _ShowList(node, name);
        return;
    }
    fWorking = changed;
    _Changed(path.c_str(), sen::list::Join(texts, kListSeparator).c_str());
}


void ShojiMessageView::_Refuse(const std::string& path, const std::string& text, status_t status)
{
    _Show(path);

    BMessage refused(form::kRefused);
    refused.AddString(form::kFieldPath, path.c_str());
    refused.AddString(form::kFieldValue, text.c_str());
    refused.AddInt32(form::kFieldStatus, status);
    refused.AddString(form::kFieldDetail, status == B_BAD_VALUE ? "The value does not fit." : strerror(status));
    refused.AddInt32(form::kFieldProtocol, form::kProtocol);
    if (fTarget.IsValid())
        fTarget.SendMessage(&refused);
}


// the control of a value shows the value that the working copy has
void ShojiMessageView::_Show(const std::string& path)
{
    // a cell of a table: the rows are made again from the working copy
    for (const Table& table : fTables) {
        if (InTable(path, table.path)) {
            _RefreshTables(path);
            return;
        }
    }

    BView* control = ControlFor(path.c_str());
    std::string text;
    if (control == NULL || GetText(fWorking, path, &text) != B_OK)
        return;
    _SetControlText(control, text);
}


// A control shows a value as text (whatever its kind is: a field, a check box, a spinner, a date, a group of radio buttons).
void ShojiMessageView::_SetControlText(BView* control, const std::string& text)
{
    if (BTextControl* textControl = dynamic_cast<BTextControl*>(control)) {
        if (text != textControl->Text())
            textControl->SetText(text.c_str());
    } else if (BCheckBox* checkBox = dynamic_cast<BCheckBox*>(control)) {
        checkBox->SetValue(text == "true" ? B_CONTROL_ON : B_CONTROL_OFF);
    } else if (BSpinner* spinner = dynamic_cast<BSpinner*>(control)) {
        const int32 value = (int32)strtol(text.c_str(), NULL, 10);
        if (spinner->Value() != value)
            spinner->SetValue(value);
    } else if (BDecimalSpinner* decimal = dynamic_cast<BDecimalSpinner*>(control)) {
        const double value = strtod(text.c_str(), NULL);
        if (decimal->Value() != value)
            decimal->SetValue(value);
    } else if (ValueSlider* slider = dynamic_cast<ValueSlider*>(control)) {
        slider->SetNumber(strtod(text.c_str(), NULL));
    } else if (ShojiDateControl* date = dynamic_cast<ShojiDateControl*>(control)) {
        if (ShojiDateControl::IsDateText(text.c_str()) && date->DateText() != text.c_str())
            date->SetDateText(text.c_str());
    } else if (ShojiNoteView* note = dynamic_cast<ShojiNoteView*>(control)) {
        note->SetText(text);
    } else if (ShojiFontControl* font = dynamic_cast<ShojiFontControl*>(control)) {
        font->SetValue(text);
    } else if (BStringView* line = dynamic_cast<BStringView*>(control)) {
        line->SetText(text.c_str());
    } else if (BMenuField* menuField = dynamic_cast<BMenuField*>(control)) {
        // (the item of the value is marked, the menu shows it)
        BMenu* menu = menuField->Menu();
        for (int32 i = 0; menu != NULL && i < menu->CountItems(); i++) {
            BMenuItem* item = menu->ItemAt(i);
            if (item->Message() != NULL && text == item->Message()->GetString("value", ""))
                item->SetMarked(true);
        }
    } else if (BGroupView* radio = dynamic_cast<BGroupView*>(control)) {
        for (int32 i = 0; i < radio->CountChildren(); i++) {
            BRadioButton* button = dynamic_cast<BRadioButton*>(radio->ChildAt(i));
            if (button != NULL && button->Message() != NULL)
                button->SetValue(text == button->Message()->GetString("value", "") ? B_CONTROL_ON : B_CONTROL_OFF);
        }
    }
}


// A control whose schema has `enabled_when` is enabled while the condition holds, and only if the form can be edited at all. The condition is `key=value` (the field `key` of the
// same message has that value), several of them with `&` (all hold) and alternatives with `|` (one holds): `mode=custom&flag=true|mode=other`.
void ShojiMessageView::_UpdateEnabled()
{
    BMessage message;
    if (fPane == NULL || !NodeIn(fWorking, fNode, &message))
        return;
    const std::string key = fNode.empty() ? std::string() : _SchemaKey(fNode);
    const std::vector<Known>& known = fKnown[fNode];
    // (a rule sees what is in the text fields now, also what is not kept yet: a switch that needs a key can be used as soon as one is typed)
    for (size_t i = 0; i < known.size(); i++) {
        BTextControl* typed = dynamic_cast<BTextControl*>(ControlFor(ChildPath(fNode, known[i].name).c_str()));
        if (typed != NULL)
            message.ReplaceString(known[i].name.c_str(), typed->Text());
    }
    for (size_t i = 0; i < known.size(); i++) {
        const BMessage attributes = _SchemaOf(ChildPath(key, known[i].name));
        const char* rule = NULL;
        if (attributes.FindString(form::kAttrEnabledWhen, &rule) != B_OK || rule == NULL)
            continue;

        bool enabled = ConditionHolds(rule, message);
        enabled = enabled && fEditable;

        BView* control = ControlFor(ChildPath(fNode, known[i].name).c_str());
        if (BControl* each = dynamic_cast<BControl*>(control))
            each->SetEnabled(enabled);
        else if (BMenuField* menuField = dynamic_cast<BMenuField*>(control))
            menuField->SetEnabled(enabled);
        else if (ShojiFontControl* font = dynamic_cast<ShojiFontControl*>(control))
            font->SetEnabled(enabled);
    }
}


void ShojiMessageView::_ShowList(const std::string& node, const std::string& name)
{
    ShojiListControl* list = dynamic_cast<ShojiListControl*>(ControlFor(ChildPath(node, name).c_str()));
    BMessage message;
    if (list == NULL || !NodeIn(fWorking, node, &message))
        return;

    const FieldInfo info = detail::InfoOf(message);
    type_code type = 0;
    int32 values = 0;
    std::vector<std::string> texts;
    if (message.GetInfo(name.c_str(), &type, &values) == B_OK) {
        for (int32 i = 0; i < values; i++) {
            std::string text;
            const std::string segment = SegmentFor(name, (size_t)i, (size_t)values, info);
            if (!segment.empty() && GetText(message, EscapeSegment(segment), &text) == B_OK)
                texts.push_back(text);
        }
    }
    list->SetListText(sen::list::Join(texts, kListSeparator).c_str());
}


// the data of the owner: `settings`, and the optional schema, defaults, target, editable and root_label (SenSettingsForm.h)
void ShojiMessageView::_HandleSetData(BMessage* message)
{
    BMessenger target;
    message->FindMessenger(form::kFieldTarget, &target);

    // a protocol that is newer than this form: not guessed at, the owner is told
    const int32 protocol = message->GetInt32(form::kFieldProtocol, form::kProtocol);
    BMessage settings;
    status_t result = protocol > form::kProtocol ? B_NOT_SUPPORTED : message->FindMessage(form::kFieldSettings, &settings);
    if (result != B_OK) {
        if (result != B_NOT_SUPPORTED)
            result = B_BAD_VALUE;
        if (target.IsValid()) {
            BMessage refused(form::kRefused);
            refused.AddInt32(form::kFieldStatus, result);
            refused.AddString(form::kFieldDetail, result == B_NOT_SUPPORTED ? "The form does not know this protocol." : "The data has no settings.");
            refused.AddInt32(form::kFieldProtocol, form::kProtocol);
            target.SendMessage(&refused);
        }
        _Reply(message, result);
        return;
    }

    BMessage schema, defaults;
    const bool hasSchema = message->FindMessage(form::kFieldSchema, &schema) == B_OK;
    const bool hasDefaults = message->FindMessage(form::kFieldDefaults, &defaults) == B_OK;
    SetTarget(target);
    const char* rootLabel;
    if (message->FindString(form::kFieldRootLabel, &rootLabel) == B_OK) {
        fRootLabel = rootLabel;
    }
    fEditable = message->GetBool(form::kFieldEditable, true);
    SetData(settings, hasSchema ? &schema : NULL, hasDefaults ? &defaults : NULL);
    _Reply(message, B_OK);
}


// answers a message that is waited for
void ShojiMessageView::_Reply(BMessage* message, status_t result)
{
    if (!message->IsSourceWaiting())
        return;
    BMessage reply(B_REPLY);
    reply.AddInt32(form::kFieldResult, result);
    reply.AddInt32(form::kFieldProtocol, form::kProtocol);
    message->SendReply(&reply);
}


// A row of a table was moved (the table that the schema calls `reorderable`): the rows of the array are moved the same in the working copy, and the target is told the whole
// message, in which the array has the new order (a change of one value does not tell an order). The rows are made again, because their cells are named by their row.
void ShojiMessageView::_ReorderRows(const std::string& tablePath, int32 from, int32 to)
{
    for (const Table& table : fTables) {
        if (table.path != tablePath || table.kind != "table")
            continue;
        BMessage changed(fWorking);
        if (fEditable && MoveValue(&changed, table.node, table.name, from, to) == B_OK) {
            fWorking = changed;
            _RefreshTables(std::string());
            _Changed(NULL, NULL);
        } else {
            _RefreshTables(std::string());
        }
        return;
    }
}


// tells the target of a change of one value, or (no path) of the whole message
void ShojiMessageView::_Changed(const char* path, const char* value)
{
    if (!fTarget.IsValid())
        return;

    BMessage changed(form::kChanged);
    if (path != NULL) {
        changed.AddString(form::kFieldPath, path);
        changed.AddString(form::kFieldValue, value != NULL ? value : "");
    }
    changed.AddMessage(form::kFieldSettings, &fWorking);
    changed.AddInt32(form::kFieldProtocol, form::kProtocol);
    fTarget.SendMessage(&changed);
}
