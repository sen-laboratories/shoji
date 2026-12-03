/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <View.h>

class BScrollBar;

/**
 * Holds the form of an entity (a view that is laid out by its own layout) and scrolls it vertically when the window is lower than the form needs: the window can be made as low as one likes, the
 * form keeps its height and a scroll bar moves it. Its own minimum height is small (the form's would keep the window from getting lower); its preferred size is the form's, so a window opens as
 * high as the form needs. The scroll bar is made here, in a column of its own that ends above the resize corner of the window (as in the windows of Akita); put the column beside the
 * scroller (BarColumn()). The column is hidden while there is nothing to scroll.
 */
class ShojiFormScroller : public BView {
    public:
                            ShojiFormScroller(BView* content);

        /** the vertical scroll bar of the scroller */
        BScrollBar*         ScrollBar() const { return fBar; }
        /** the column with the scroll bar and the room for the resize corner below it: a view of its own, to be added to the window beside the scroller */
        BView*              BarColumn() const { return fBarColumn; }
        /** the form changed what it needs (a row was added): fit it and the scroll bar again */
        void                Update();
        /** the heights that the scroller may take (the window keeps to them): the whole form fixes both when it fits on the screen, else the most is the form's height */
        void                SetHeightLimits(float minHeight, float maxHeight);

        virtual void        AttachedToWindow();
        virtual void        FrameResized(float width, float height);
        virtual BSize       MinSize();
        virtual BSize       MaxSize();
        virtual BSize       PreferredSize();
        virtual void        GetPreferredSize(float* width, float* height);

    private:
        BView*              fContent;
        BScrollBar*         fBar;
        BView*              fBarColumn;
        bool                fBarShown;
        float               fMinHeight;
        float               fMaxHeight;
};
