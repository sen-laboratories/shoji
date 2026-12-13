/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Control.h>
#include <Messenger.h>
#include <String.h>

#include <vector>

class BListView;
class BScrollView;
class ShojiValueEditor;

/**
 * Keys and their values, one in a row (the front matter of a note), edited in the list itself as the values of a ShojiListControl are:
 *
 *   - a click selects a row; a double click, or a click on the selected row that no second click follows, edits the key or the value that was clicked; a double click on the empty
 *     part adds a row
 *   - Enter, Space and Command-E edit the value, Delete (or Backspace) removes the row, + (or Insert) adds one; Tab goes on from the key to the value
 *   - the context menu has New…, Open (never to be had: there is nothing to open), Edit and Delete
 *   - Enter or leaving the field keeps what was typed, Escape takes it back; a row without a key is none
 *
 * Every change is told to the target as kChanged, with `op` (`set`, `rename` or `remove`), `key`, and `value` or `name` (the new key). The list shows the change at once; the
 * owner sets the properties again where what it stores differs.
 */
class ShojiPropertyList : public BControl {
public:
                        ShojiPropertyList(const char* name);
    virtual            ~ShojiPropertyList();

    struct Property {
        BString     key;
        BString     value;
        bool        editable = true;    ///< the value (a key can always be renamed or removed)
    };
    /** the rows; the selection stays on its key. Nothing is changed if they are those that are shown */
    void                SetProperties(const std::vector<Property>& properties);
    void                SetChangeTarget(const BMessenger& target) { fChangeTarget = target; }
    /** the height that the list takes, which follows the number of rows */
    float               Height() const;

    virtual void        AttachedToWindow();
    virtual void        MessageReceived(BMessage* message);
    virtual void        SetEnabled(bool enabled);

    static const uint32 kChanged = 'SHpc';

private:
    friend class ShojiPropertyView;

    void                _BeginEdit(int32 index, bool key);
    void                _EndEdit(bool keep, bool next);
    void                _Add();
    void                _Delete();
    void                _Tell(const char* op, const BString& key, const char* field = NULL, const BString& text = BString());
    void                _Size();
    void                _Columns();

    BListView*          fList;
    BScrollView*        fScroll;
    ShojiValueEditor*   fEditor;
    BMessenger          fChangeTarget;
    int32               fEditing;       // the row that is edited, -1: none
    bool                fEditingKey;
    bool                fEditingNew;    // the row was added and is not told yet
    float               fKeyWidth;
};
