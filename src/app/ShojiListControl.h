/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Alignment.h>
#include <Control.h>
#include <Message.h>
#include <Messenger.h>
#include <String.h>

#include <vector>

class BBitmap;
class BListView;
class BScrollView;
class BTextView;
class ShojiValueEditor;

/**
 * The value of an attribute that is a list (the attribute info of its MIME type says so, see sento SenAttrInfo.h) as a list of values instead of one
 * string with separators. The values are edited in the list itself, there are no buttons and no field beside it:
 *
 *   - a click selects a value; a double click opens it (CanOpen(): an address, the value of an external list), a double click on the empty part of the list adds one
 *   - a click on the value that is selected already, which no second click follows (a slow double click, as in the Finder), changes it, in the list
 *   - Space or Command-E (Edit name in Tracker) on the selected value changes it, Enter too (opens it in an external list), Delete (or Backspace) removes it, + (or Insert) adds one
 *   - the context menu (right click) has the same items in every list: *New…* (a submenu New with the kinds of an external list), *Open*, *Edit* and *Delete*; what does not apply is disabled
 *   - Enter or leaving the field keeps what was typed, Escape takes it back; a value that is made empty is removed
 *
 * An address is not drawn as a link (most values of a list are not addresses, and a list of links would look like something else): it is opened by the double click.
 *
 * The text of the attribute is split and joined with the rules of SenList.h, so a value can hold the separator (it is quoted when it is stored).
 *
 * It tells its window what a text control does: the modification message when the list changes (a value was kept or removed), the message of the control (SetMessage)
 * when a change is complete (the same moment: every change of a list is one).
 *
 * ListText() is the text that was set as long as the list was not changed: a value that somebody wrote as `a; b` is not rewritten as `a;b` by looking at it.
 *
 * A list can also show what is not one attribute (the accounts of a person, which are relations): SetExternalTarget(). Its values are then set with SetEntries() (with an icon and
 * a tooltip each), and what the user does is told to the target instead of being done in the list: a value that is typed (kExternalAdd, with the hint of the menu item that asked
 * for it), the selected value that is deleted (kExternalDelete), the one that is opened by a double click or Enter (kExternalOpen) and the one whose text was changed in the list
 * (kExternalEdit, with "text"), each with the data of its entry. The target sets the entries again when the change is made.
 *
 * In the column of lists of a form (FormColumns) the list fills the height that it gets (SetFillsHeight): the lists of the column share its height by the number of their values.
 */
class ShojiListControl : public BControl {
public:
                        /** @param label shown on the left, the width of @p divider (as the label of a text control), NULL for none; it is in the middle of the height of the
                         *  list */
                        ShojiListControl(const char* name, char separator, const char* label = NULL, float divider = 0, alignment labelAlignment = B_ALIGN_LEFT);
    virtual            ~ShojiListControl();

    /** the width that the label was made with (0: there is none, or it has its own) */
    float               LabelWidth() const { return fLabelWidth; }
    /** a wider column of labels in the form that the list stands in: the label follows */
    void                SetLabelWidth(float width);

    /** The values of the list from a text (the attribute) in the format of the list; nothing is edited yet. */
    void                SetListText(const char* text);
    /** The text of the attribute: the one that was set if nothing was changed, else the values joined. */
    BString             ListText() const;

    char                Separator() const { return fSeparator; }

    /** sent (a copy, with the control as source) to the target when the list changes */
    void                SetModificationMessage(BMessage* message);

    /** the list and its field can send to the control (the mouse and the keys are what they hand to it): for tests */
    bool                IsConnected() const;

    /** the list takes the height that its place gives (at least a few rows); in a column of lists it asks for a share of the height by the number of its values */
    void                SetFillsHeight(bool fills);
    int32               CountValues() const;

    /** a value of a list that is not an attribute: its text, its icon (the list owns it), its tooltip and what the target needs to know of it */
    struct Entry {
        Entry() : icon(NULL) {}
        BString     text;
        BBitmap*    icon;
        BString     tip;
        BMessage    data;
    };
    /** the list shows values of something else (see above): adding, deleting and opening are told to @p target */
    void                SetExternalTarget(const BMessenger& target);
    bool                IsExternal() const { return fExternal.IsValid(); }
    /** the values of an external list; the icons are taken over */
    void                SetEntries(std::vector<Entry>& entries);
    /** an item of the submenu New of the context menu that adds a value of a kind (New > GitHub…): @p hint goes with the value that is typed */
    void                AddChoice(const char* label, const char* hint);
    /** the first item of that submenu, which adds a value of any kind (Handle or address…) */
    void                SetAnyChoiceLabel(const char* label);
    /** every value of the list shows the icon of this MIME type (the Person icon for authors, the Topic icon for topics); none by default. Set it before the values. */
    void                SetValueIconType(const char* mimeType);
    /** whether the value can be opened: a value of an external list, an address (https://…, www.…, mailto:…) */
    bool                CanOpen(int32 index) const;

    virtual void        AttachedToWindow();
    virtual void        MessageReceived(BMessage* message);
    virtual void        SetEnabled(bool enabled);

    // what the list asks of the control (messages of the list and of the editor, and the menu)
    enum {
        kAddValue       = 'LCad',
        kDeleteValue    = 'LCrm',
        kEditValue      = 'LCed',
        kOpenValue      = 'LCop',
        kSlowClickEdit  = 'LCsc',
        kEditorKept     = 'LCok',
        kEditorCancelled= 'LCcn',
        // what an external list tells its target (with "text" and "hint", or "data", and "list": the name of the control)
        kExternalAdd    = 'LCxa',
        kExternalDelete = 'LCxd',
        kExternalOpen   = 'LCxo',
        kExternalEdit   = 'LCxe'
    };

private:
    friend class ShojiValueEditor;

    void                _BeginEdit(int32 index, bool isNew);
    void                _EndEdit(bool keep);
    void                _AddValue();
    void                _DeleteSelected();
    void                _Changed();
    void                _SizeForValues();
    void                _UpdateWeight();
    void                _OpenSelected();

    BListView*          fList;
    BScrollView*        fScroll;
    ShojiValueEditor*   fEditor;
    int32               fEditing;       // the index of the value that is edited, -1: none
    bool                fEditingNew;    // it was made for this editing: it goes if nothing is kept
    char                fSeparator;
    bool                fEdited;
    BString             fOriginal;
    BMessage*           fModificationMessage;
    bool                fFillsHeight;
    float               fLabelWidth;
    BMessenger          fExternal;
    BMessage            fChoices;       // "label" and "hint" of the items that add a value of a kind, "any": the label of the one that adds any
    BString             fIconType;      // the type whose icon the values show
    BString             fAddHint;       // the hint of the value that is being typed
};
