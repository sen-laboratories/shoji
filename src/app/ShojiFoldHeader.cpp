/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiFoldHeader.h"

#include <ControlLook.h>
#include <LayoutUtils.h>
#include <Window.h>


ShojiFoldHeader::ShojiFoldHeader(const char* name, const char* label, BMessage* message)
    :
    BControl(name, label, message, B_WILL_DRAW | B_NAVIGABLE)
{
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
}


float ShojiFoldHeader::_ArrowSize() const
{
    return ceilf(be_plain_font->Size() * 0.75f);
}


void ShojiFoldHeader::Draw(BRect updateRect)
{
    const float size = _ArrowSize();
    const float middle = floorf(Bounds().Height() / 2);
    const float start = max_c(0.0f, floorf(Bounds().Width() - ContentWidth()));
    BRect arrow(start, middle - size / 2, start + size, middle + size / 2);
    // (the arrow leaves the colour of the pen changed)
    PushState();
    be_control_look->DrawArrowShape(this, arrow, updateRect, ViewColor(),
        Value() == B_CONTROL_ON ? BControlLook::B_DOWN_ARROW : BControlLook::B_RIGHT_ARROW, 0, B_DARKEN_4_TINT);
    PopState();

    font_height height;
    GetFontHeight(&height);
    const float left = start + size + be_control_look->DefaultLabelSpacing();
    const float baseline = floorf((Bounds().Height() + height.ascent - height.descent) / 2);
    SetHighUIColor(B_PANEL_TEXT_COLOR);
    DrawString(Label(), BPoint(left, baseline));
    if (IsFocus() && Window() != NULL && Window()->IsActive()) {
        SetHighUIColor(B_KEYBOARD_NAVIGATION_COLOR);
        StrokeLine(BPoint(left, baseline + 2), BPoint(left + StringWidth(Label()), baseline + 2));
    }
}


void ShojiFoldHeader::_Toggle()
{
    if (!IsEnabled())
        return;
    SetValue(Value() == B_CONTROL_ON ? B_CONTROL_OFF : B_CONTROL_ON);
    Invoke();
}


void ShojiFoldHeader::MouseDown(BPoint where)
{
    _Toggle();
}


void ShojiFoldHeader::KeyDown(const char* bytes, int32 count)
{
    if (count == 1 && (bytes[0] == B_SPACE || bytes[0] == B_ENTER))
        _Toggle();
    else
        BControl::KeyDown(bytes, count);
}


float ShojiFoldHeader::ContentWidth() const
{
    return _ArrowSize() + be_control_look->DefaultLabelSpacing() + ceilf(be_plain_font->StringWidth(Label()));
}


BSize ShojiFoldHeader::PreferredSize()
{
    font_height height;
    GetFontHeight(&height);
    return BLayoutUtils::ComposeSize(ExplicitPreferredSize(), BSize(ContentWidth(), ceilf(height.ascent + height.descent) + 4));
}


BSize ShojiFoldHeader::MinSize()
{
    return BLayoutUtils::ComposeSize(ExplicitMinSize(), PreferredSize());
}


BSize ShojiFoldHeader::MaxSize()
{
    return BLayoutUtils::ComposeSize(ExplicitMaxSize(), PreferredSize());
}
