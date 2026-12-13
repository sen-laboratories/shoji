/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <TextView.h>
#include <Messenger.h>

#include "ShojiListControl.h"

// ---- the editor: a text field that lies over the value that is edited

/**
 * The text field in the list. Enter keeps what was typed and Escape takes it back (both tell the control), and so does leaving the field: the value is kept (that is
 * what a field of a form does, too).
 */
class ShojiValueEditor : public BTextView {
public:
    ShojiValueEditor()
        :
        BTextView("value editor", B_WILL_DRAW),
        fDone(false)
    {
        SetWordWrap(false);
        SetViewUIColor(B_DOCUMENT_BACKGROUND_COLOR);
        SetLowUIColor(B_DOCUMENT_BACKGROUND_COLOR);
        SetStylable(false);
        SetInsets(7, 1, 3, 1);
    }

    /** where Enter, Escape and leaving the field are told: the control, once it is in a window (a messenger to a handler that has no looper is none) */
    void SetTarget(const BMessenger& target) { fTarget = target; }
    bool HasTarget() const { return fTarget.IsValid(); }

    /** Tab keeps the value too, and is told as @p what (a list with two columns goes on to the next) */
    void SetTabMessage(uint32 what) { fTabMessage = what; }

    /** the field is shown for a value: not done yet */
    void Reset() { fDone = false; }

    virtual void KeyDown(const char* bytes, int32 numBytes)
    {
        if (numBytes == 1 && (bytes[0] == B_RETURN || bytes[0] == B_ESCAPE)) {
            Finish(bytes[0] == B_RETURN ? ShojiListControl::kEditorKept : ShojiListControl::kEditorCancelled);
            return;
        }
        if (numBytes == 1 && bytes[0] == B_TAB && fTabMessage != 0) {
            Finish(fTabMessage);
            return;
        }
        BTextView::KeyDown(bytes, numBytes);
    }

    virtual void MakeFocus(bool focus = true)
    {
        BTextView::MakeFocus(focus);
        if (!focus && !IsHidden())
            Finish(ShojiListControl::kEditorKept);
    }

    virtual void Draw(BRect updateRect)
    {
        BTextView::Draw(updateRect);
        // the edge: this is the one field of the list, it has to stand out from the values
        SetHighUIColor(B_CONTROL_BORDER_COLOR);
        StrokeRect(Bounds());
    }

private:
    void Finish(uint32 what)
    {
        if (fDone)
            return;
        fDone = true;
        fTarget.SendMessage(what);
    }

    BMessenger  fTarget;
    bool        fDone;
    uint32      fTabMessage = 0;
};
