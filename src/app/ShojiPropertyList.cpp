/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */

#include "ShojiPropertyList.h"

#include <Catalog.h>
#include <ControlLook.h>
#include <Font.h>
#include <GroupLayout.h>
#include <ListItem.h>
#include <ListView.h>
#include <MenuItem.h>
#include <MessageRunner.h>
#include <ScrollView.h>
#include <Window.h>

#include <math.h>

#include <algorithm>

#include "ShojiContextMenu.h"
#include "ShojiValueEditor.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ShojiPropertyList"


enum {
    kAddRow         = 'PLad',
    kDeleteRow      = 'PLrm',
    kEditRow        = 'PLed',
    kEditCell       = 'PLec',   // "index", "key": a double or a slow second click
    kEditorTabbed   = 'PLtb',
    kEditShortcut   = 'SHek'    // (the one that the lists add to the window: it goes to the view in focus)
};

static const int32 kMostRows = 5;


class ShojiPropertyItem : public BListItem {
public:
    ShojiPropertyItem(const ShojiPropertyList::Property& property)
        :
        fProperty(property)
    {
    }

    ShojiPropertyList::Property& Property() { return fProperty; }
    void SetKeyWidth(float width) { fKeyWidth = width; }

    virtual void DrawItem(BView* owner, BRect frame, bool complete)
    {
        rgb_color background = owner->ViewColor();
        if (IsSelected()) {
            background = ui_color(B_LIST_SELECTED_BACKGROUND_COLOR);
        } else if (const BListView* list = dynamic_cast<BListView*>(owner)) {
            if (list->IndexOf(this) % 2 == 1)
                background = background.IsLight() ? tint_color(background, 1.045f) : tint_color(background, 0.9f);
        }
        owner->SetHighColor(background);
        owner->FillRect(frame);

        const float spacing = be_control_look->DefaultLabelSpacing();
        font_height height;
        owner->GetFontHeight(&height);
        const float baseline = floorf(frame.top + (frame.Height() + height.ascent - height.descent) / 2);
        owner->SetLowColor(background);
        const rgb_color text = ui_color(IsSelected() ? B_LIST_SELECTED_ITEM_TEXT_COLOR : B_LIST_ITEM_TEXT_COLOR);

        BString key(fProperty.key);
        owner->TruncateString(&key, B_TRUNCATE_END, fKeyWidth - spacing);
        owner->SetHighColor(mix_color(text, background, 90));
        owner->DrawString(key, BPoint(frame.left + spacing, baseline));

        BString value(fProperty.value);
        owner->TruncateString(&value, B_TRUNCATE_END, frame.Width() - fKeyWidth - 2 * spacing);
        owner->SetHighColor(fProperty.editable ? text : mix_color(text, background, 128));
        owner->DrawString(value, BPoint(frame.left + fKeyWidth + spacing, baseline));
    }

private:
    ShojiPropertyList::Property fProperty;
    float                       fKeyWidth = 0;
};


class ShojiPropertyView : public BListView {
public:
    ShojiPropertyView()
        :
        BListView("properties", B_SINGLE_SELECTION_LIST, B_WILL_DRAW | B_NAVIGABLE | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE)
    {
    }

    virtual ~ShojiPropertyView()
    {
        delete fEditRunner;
    }

    void SetControl(const BMessenger& control) { fControl = control; }
    void SetEditable(bool editable) { fEditable = editable; }
    void SetKeyWidth(float width) { fKeyWidth = width; }

    void CancelPendingEdit()
    {
        delete fEditRunner;
        fEditRunner = NULL;
    }

    virtual void AttachedToWindow()
    {
        BListView::AttachedToWindow();
        Window()->AddShortcut('E', B_COMMAND_KEY, new BMessage(kEditShortcut), NULL);
    }

    virtual void Draw(BRect updateRect)
    {
        BListView::Draw(updateRect);
        if (CountItems() > 0)
            return;
        PushState();
        SetHighColor(mix_color(ui_color(B_LIST_ITEM_TEXT_COLOR), ViewColor(), 140));
        SetLowColor(ViewColor());
        font_height height;
        GetFontHeight(&height);
        DrawString(B_TRANSLATE("No front matter yet — double-click to add a property."), BPoint(be_control_look->DefaultLabelSpacing(), ceilf(height.ascent) + 3));
        PopState();
    }

    virtual void MouseDown(BPoint where)
    {
        BMessage* message = Window() != NULL ? Window()->CurrentMessage() : NULL;
        const int32 buttons = message != NULL ? message->GetInt32("buttons", 0) : 0;
        const int32 clicks = message != NULL ? message->GetInt32("clicks", 1) : 1;
        const int32 index = IndexOf(where);
        const bool wasSelected = index >= 0 && IsItemSelected(index) && IsFocus();
        const bool onKey = where.x < fKeyWidth;
        CancelPendingEdit();
        MakeFocus(true);

        if ((buttons & B_SECONDARY_MOUSE_BUTTON) != 0) {
            if (shoji::ContextMenu::IsOpen())
                return;
            if (index >= 0)
                Select(index);
            else
                DeselectAll();
            _ShowMenu(ConvertToScreen(where));
            return;
        }

        BMessage edit(kEditCell);
        edit.AddInt32("index", index);
        edit.AddBool("key", onKey);
        if (clicks >= 2) {
            if (!fEditable)
                return;
            if (index >= 0) {
                Select(index);
                fControl.SendMessage(&edit);
            } else {
                DeselectAll();
                fControl.SendMessage(kAddRow);
            }
            return;
        }

        BListView::MouseDown(where);
        if (wasSelected && fEditable && CurrentSelection() == index) {
            bigtime_t interval = 500000;
            get_click_speed(&interval);
            fEditRunner = new BMessageRunner(fControl, &edit, interval + 50000, 1);
        }
    }

    virtual void MessageReceived(BMessage* message)
    {
        if (message->what == kEditShortcut) {
            if (fEditable && CurrentSelection() >= 0)
                fControl.SendMessage(kEditRow);
            return;
        }
        BListView::MessageReceived(message);
    }

    virtual void KeyDown(const char* bytes, int32 numBytes)
    {
        CancelPendingEdit();
        BMessage* event = Window() != NULL ? Window()->CurrentMessage() : NULL;
        const int32 mods = event != NULL ? event->GetInt32("modifiers", modifiers()) : modifiers();
        const bool shortcut = (mods & (B_COMMAND_KEY | B_CONTROL_KEY)) != 0;
        if (fEditable && numBytes == 1 && !shortcut) {
            switch (bytes[0]) {
                case B_DELETE:
                case B_BACKSPACE:
                    if (CurrentSelection() >= 0)
                        fControl.SendMessage(kDeleteRow);
                    return;
                case B_INSERT:
                case '+':
                    fControl.SendMessage(kAddRow);
                    return;
                case B_ENTER:
                case B_SPACE:
                    if (CurrentSelection() >= 0)
                        fControl.SendMessage(kEditRow);
                    return;
                default:
                    break;
            }
        }
        BListView::KeyDown(bytes, numBytes);
    }

private:
    void _ShowMenu(BPoint screenWhere)
    {
        shoji::ContextMenu* menu = new shoji::ContextMenu("properties");
        const bool selected = CurrentSelection() >= 0;
        BMenuItem* add = new BMenuItem(B_TRANSLATE("New" B_UTF8_ELLIPSIS), new BMessage(kAddRow));
        add->SetEnabled(fEditable);
        menu->AddItem(add);
        menu->AddSeparatorItem();
        BMenuItem* open = new BMenuItem(B_TRANSLATE("Open"), NULL);
        open->SetEnabled(false);
        menu->AddItem(open);
        BMenuItem* edit = new BMenuItem(B_TRANSLATE("Edit"), new BMessage(kEditRow));
        edit->SetEnabled(fEditable && selected);
        menu->AddItem(edit);
        BMenuItem* remove = new BMenuItem(B_TRANSLATE("Delete"), new BMessage(kDeleteRow));
        remove->SetEnabled(fEditable && selected);
        menu->AddItem(remove);
        menu->SetTargetForItems(fControl);
        menu->Open(screenWhere);
    }

    BMessenger      fControl;
    bool            fEditable = true;
    float           fKeyWidth = 0;
    BMessageRunner* fEditRunner = NULL;
};


ShojiPropertyList::ShojiPropertyList(const char* name)
    :
    BControl(name, NULL, NULL, B_WILL_DRAW),
    fEditing(-1),
    fEditingKey(false),
    fEditingNew(false),
    fKeyWidth(0)
{
    ShojiPropertyView* list = new ShojiPropertyView();
    fList = list;
    fScroll = new BScrollView("scroll", fList, 0, false, true, B_FANCY_BORDER);
    fEditor = new ShojiValueEditor();
    fEditor->SetTabMessage(kEditorTabbed);
    fEditor->Hide();
    fList->AddChild(fEditor);

    BGroupLayout* root = new BGroupLayout(B_VERTICAL, 0);
    SetLayout(root);
    root->AddView(fScroll);
    _Columns();
    _Size();
}


ShojiPropertyList::~ShojiPropertyList()
{
    while (BListItem* item = fList->RemoveItem((int32) 0))
        delete item;
}


void ShojiPropertyList::AttachedToWindow()
{
    BControl::AttachedToWindow();
    static_cast<ShojiPropertyView*>(fList)->SetControl(BMessenger(this));
    fEditor->SetTarget(BMessenger(this));
}


void ShojiPropertyList::SetEnabled(bool enabled)
{
    BControl::SetEnabled(enabled);
    if (!enabled && fEditing >= 0)
        _EndEdit(false, false);
    static_cast<ShojiPropertyView*>(fList)->SetEditable(enabled);
}


float ShojiPropertyList::Height() const
{
    return fScroll->ExplicitMinSize().height;
}


// as high as the rows need, with an empty one to double-click, up to a few
void ShojiPropertyList::_Size()
{
    font_height height;
    be_plain_font->GetHeight(&height);
    const float row = ceilf(height.ascent) + ceilf(height.descent) + ceilf(height.leading) + 4;
    const int32 rows = std::max<int32>(2, std::min<int32>(kMostRows, fList->CountItems() + 1));
    fScroll->SetExplicitMinSize(BSize(B_SIZE_UNSET, row * rows));
    fScroll->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, row * rows));
    SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
    InvalidateLayout();
}


// the keys have the width of the widest one (and a little more than a short word)
void ShojiPropertyList::_Columns()
{
    float width = be_plain_font->StringWidth("MMMMMM");
    for (int32 i = 0; i < fList->CountItems(); i++)
        width = std::max(width, be_plain_font->StringWidth(static_cast<ShojiPropertyItem*>(fList->ItemAt(i))->Property().key));
    fKeyWidth = ceilf(std::min(width, be_plain_font->StringWidth("M") * 20) + 2 * be_control_look->DefaultLabelSpacing());
    for (int32 i = 0; i < fList->CountItems(); i++)
        static_cast<ShojiPropertyItem*>(fList->ItemAt(i))->SetKeyWidth(fKeyWidth);
    static_cast<ShojiPropertyView*>(fList)->SetKeyWidth(fKeyWidth);
    fList->Invalidate();
}


void ShojiPropertyList::SetProperties(const std::vector<Property>& properties)
{
    bool same = (int32) properties.size() == fList->CountItems();
    for (size_t i = 0; same && i < properties.size(); i++) {
        const Property& shown = static_cast<ShojiPropertyItem*>(fList->ItemAt(i))->Property();
        same = shown.key == properties[i].key && shown.value == properties[i].value && shown.editable == properties[i].editable;
    }
    if (same)
        return;

    static_cast<ShojiPropertyView*>(fList)->CancelPendingEdit();
    if (fEditing >= 0)
        _EndEdit(false, false);
    BString selected;
    if (ShojiPropertyItem* item = static_cast<ShojiPropertyItem*>(fList->ItemAt(fList->CurrentSelection())))
        selected = item->Property().key;
    while (BListItem* item = fList->RemoveItem((int32) 0))
        delete item;
    for (const Property& property : properties) {
        fList->AddItem(new ShojiPropertyItem(property));
        if (property.key == selected)
            fList->Select(fList->CountItems() - 1);
    }
    _Columns();
    _Size();
}


void ShojiPropertyList::_Tell(const char* op, const BString& key, const char* field, const BString& text)
{
    BMessage changed(kChanged);
    changed.AddString("op", op);
    changed.AddString("key", key);
    if (field != NULL)
        changed.AddString(field, text);
    fChangeTarget.SendMessage(&changed);
}


void ShojiPropertyList::_BeginEdit(int32 index, bool key)
{
    if (!IsEnabled() || index < 0 || index >= fList->CountItems())
        return;
    static_cast<ShojiPropertyView*>(fList)->CancelPendingEdit();
    if (fEditing >= 0)
        _EndEdit(true, false);
    ShojiPropertyItem* item = static_cast<ShojiPropertyItem*>(fList->ItemAt(std::min(index, fList->CountItems() - 1)));
    if (item == NULL)
        return;
    index = fList->IndexOf(item);
    // (a value that is no plain value or list is edited in the text of the note only)
    if (!key && !item->Property().editable)
        return;

    fEditing = index;
    fEditingKey = key;
    fList->Select(index);
    fList->ScrollTo(BPoint(0, std::max(0.0f, fList->ItemFrame(index).bottom - fList->Bounds().Height())));

    BRect frame = fList->ItemFrame(index);
    if (key)
        frame.right = frame.left + fKeyWidth;
    else {
        frame.left += fKeyWidth;
        frame.right = std::max(frame.right, fList->Bounds().right);
    }
    fEditor->Reset();
    fEditor->SetText(key ? item->Property().key.String() : item->Property().value.String());
    fEditor->MoveTo(frame.LeftTop());
    fEditor->ResizeTo(frame.Width(), frame.Height());
    fEditor->Show();
    fEditor->MakeFocus(true);
    fEditor->SelectAll();
}


/** @param next Tab: on from the key to the value */
void ShojiPropertyList::_EndEdit(bool keep, bool next)
{
    if (fEditing < 0)
        return;
    const int32 index = fEditing;
    const bool wasKey = fEditingKey;
    fEditing = -1;

    BString text(fEditor->Text());
    text.Trim();
    if (!fEditor->IsHidden())
        fEditor->Hide();

    ShojiPropertyItem* item = static_cast<ShojiPropertyItem*>(fList->ItemAt(index));
    if (item == NULL)
        return;
    Property& property = item->Property();

    if (fEditingNew) {
        if (wasKey) {
            // the key of a new row: a key that another row has selects that one instead
            bool taken = false;
            for (int32 i = 0; i < fList->CountItems(); i++) {
                if (i != index && static_cast<ShojiPropertyItem*>(fList->ItemAt(i))->Property().key.ICompare(text) == 0)
                    taken = true;
            }
            if (!keep || text.IsEmpty() || taken) {
                fEditingNew = false;
                delete fList->RemoveItem(index);
                _Size();
                fList->MakeFocus(true);
                return;
            }
            property.key = text;
            _Columns();
            _BeginEdit(index, false);
            return;
        }
        fEditingNew = false;
        if (keep)
            property.value = text;
        fList->InvalidateItem(index);
        _Tell("set", property.key, "value", property.value);
    } else if (keep && wasKey) {
        if (!text.IsEmpty() && text != property.key) {
            const BString old = property.key;
            property.key = text;
            _Columns();
            _Tell("rename", old, "name", text);
        }
    } else if (keep && text != property.value) {
        property.value = text;
        fList->InvalidateItem(index);
        _Tell("set", property.key, "value", text);
    }

    if (next && wasKey) {
        _BeginEdit(index, false);
        return;
    }
    fList->MakeFocus(true);
}


void ShojiPropertyList::_Add()
{
    if (!IsEnabled())
        return;
    if (fEditing >= 0)
        _EndEdit(true, false);
    ShojiPropertyItem* item = new ShojiPropertyItem(Property());
    item->SetKeyWidth(fKeyWidth);
    fList->AddItem(item);
    _Size();
    fEditingNew = true;
    _BeginEdit(fList->IndexOf(item), true);
}


void ShojiPropertyList::_Delete()
{
    if (!IsEnabled())
        return;
    if (fEditing >= 0)
        _EndEdit(false, false);
    const int32 selected = fList->CurrentSelection();
    ShojiPropertyItem* item = static_cast<ShojiPropertyItem*>(fList->ItemAt(selected));
    if (item == NULL)
        return;
    const BString key = item->Property().key;
    delete fList->RemoveItem(selected);
    if (fList->CountItems() > 0)
        fList->Select(std::min(selected, fList->CountItems() - 1));
    _Columns();
    _Size();
    _Tell("remove", key);
}


void ShojiPropertyList::MessageReceived(BMessage* message)
{
    switch (message->what) {
        case kAddRow:
            _Add();
            break;
        case kDeleteRow:
            _Delete();
            break;
        case kEditRow:
            _BeginEdit(fList->CurrentSelection(), false);
            break;
        case kEditCell:
            if (message->GetInt32("index", -1) == fList->CurrentSelection() && fEditing < 0)
                _BeginEdit(fList->CurrentSelection(), message->GetBool("key", false));
            break;
        case ShojiListControl::kEditorKept:
            _EndEdit(true, false);
            break;
        case ShojiListControl::kEditorCancelled:
            _EndEdit(false, false);
            break;
        case kEditorTabbed:
            _EndEdit(true, true);
            break;
        default:
            BControl::MessageReceived(message);
    }
}
