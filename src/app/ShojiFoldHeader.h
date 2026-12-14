/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Control.h>

/**
 * The label of a part that can be folded away, beside that part: a small arrow and the name of the part, at the right of the room it gets, as the labels of a form
 * are. A click (or Space, Enter) opens or folds the part and sends the message; the value is B_CONTROL_ON while the part is open. Showing it is the business of the
 * target.
 */
class ShojiFoldHeader : public BControl {
    public:
                            ShojiFoldHeader(const char* name, const char* label, BMessage* message);
        virtual void        Draw(BRect updateRect);
        virtual void        MouseDown(BPoint where);
        virtual void        KeyDown(const char* bytes, int32 count);
        virtual BSize       MinSize();
        virtual BSize       MaxSize();
        virtual BSize       PreferredSize();
        /** the width of arrow and name */
        float               ContentWidth() const;

    private:
        void                _Toggle();
        float               _ArrowSize() const;
};
