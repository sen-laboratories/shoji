/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Window.h>

class BTextView;

/**
 * A note as it will look, not to be edited: its text, without the front matter, in a font and on a background (SenNoteStyle.h). The window shows what it
 * was told last (kMsgShow) and stays above the windows of its program, so that it can be watched while the look is chosen.
 */
class ShojiPreviewWindow : public BWindow {
    public:
        /** `title`; `text`: a note with its front matter; `font`: `family|style|size`, empty parts are those of the program; `color`: `#rrggbb`, else the usual one */
        static const uint32 kMsgShow = 'PVsh';

                            ShojiPreviewWindow(BRect frame);
        virtual void        MessageReceived(BMessage* message);

    private:
        BTextView*          fText;
};
