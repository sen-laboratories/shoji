/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiFormScroller.h"

#include <ControlLook.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <ScrollBar.h>
#include <SpaceLayoutItem.h>

#include <algorithm>
#include <math.h>


static const float kMinHeight = 120;


ShojiFormScroller::ShojiFormScroller(BView* content)
    :
    BView("form scroller", B_FRAME_EVENTS | B_WILL_DRAW),
    fContent(content),
    fBar(NULL),
    fBarColumn(NULL),
    fBarShown(true),
    fMinHeight(kMinHeight),
    fMaxHeight(B_SIZE_UNLIMITED)
{
    SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    AddChild(fContent);
    fBar = new BScrollBar("form scroll", this, 0, 0, B_VERTICAL);
    // (the bar as wide as the scroll bars of the system, and as high as the window less its resize corner: the corner is as high as a horizontal scroll bar)
    const float barWidth = be_control_look->GetScrollBarWidth(B_VERTICAL);
    fBar->SetExplicitMinSize(BSize(barWidth, B_SIZE_UNSET));
    fBar->SetExplicitMaxSize(BSize(barWidth, B_SIZE_UNLIMITED));
    BGroupView* column = new BGroupView("form scroll column", B_VERTICAL, 0);
    column->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
    column->GroupLayout()->AddView(fBar);
    column->GroupLayout()->AddItem(BSpaceLayoutItem::CreateVerticalStrut(be_control_look->GetScrollBarWidth(B_HORIZONTAL)));
    fBarColumn = column;
}


void
ShojiFormScroller::AttachedToWindow()
{
    BView::AttachedToWindow();
    Update();
}


void
ShojiFormScroller::FrameResized(float width, float height)
{
    Update();
}


void
ShojiFormScroller::Update()
{
    if (Window() == NULL)
        return;
    // the form is as wide as the scroller and as high as it needs, or as high as the scroller if that is more: then it fills it (and keeps its glue and centring)
    const float width = Bounds().Width() + 1;
    const float visible = Bounds().Height() + 1;
    const float height = std::max(visible, fContent->MinSize().height);
    fContent->MoveTo(0, 0);
    fContent->ResizeTo(std::max(width, fContent->MinSize().width), height);

    const float range = std::max(0.0f, ceilf(height - visible));
    fBar->SetRange(0, range);
    fBar->SetProportion(height > 0 ? visible / height : 1);
    fBar->SetSteps(be_plain_font->Size() * 2, std::max(visible - be_plain_font->Size() * 2, 1.0f));
    if (range <= 0)
        ScrollTo(0, 0);
    else if (fBar->Value() > range)
        fBar->SetValue(range);
    // (without a range there is nothing to scroll: the bar is not in the way. Its own state is kept: IsHidden() is also true while the window is not shown yet,
    //  when this runs first)
    const bool show = range > 0;
    if (fBarShown != show) {
        fBarShown = show;
        if (show)
            fBarColumn->Show();
        else
            fBarColumn->Hide();
    }
}


BSize
ShojiFormScroller::MinSize()
{
    return BSize(fContent->MinSize().width, fMinHeight);
}


BSize
ShojiFormScroller::MaxSize()
{
    return BSize(B_SIZE_UNLIMITED, fMaxHeight);
}


BSize
ShojiFormScroller::PreferredSize()
{
    const BSize preferred = fContent->PreferredSize();
    return BSize(std::max(preferred.width, fContent->MinSize().width), std::min(std::max(preferred.height, fMinHeight), fMaxHeight));
}


void
ShojiFormScroller::GetPreferredSize(float* width, float* height)
{
    const BSize size = PreferredSize();
    *width = size.width;
    *height = size.height;
}


void
ShojiFormScroller::SetHeightLimits(float minHeight, float maxHeight)
{
    fMinHeight = minHeight;
    fMaxHeight = std::max(minHeight, maxHeight);
    InvalidateLayout();
}
