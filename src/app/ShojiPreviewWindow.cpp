/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiPreviewWindow.h"

#include <stdlib.h>

#include <string>

#include <Font.h>
#include <LayoutBuilder.h>
#include <ScrollView.h>
#include <TextView.h>

#include <sen/SenNote.h>
#include <sen/SenNoteStyle.h>

#include "ShojiNoteText.h"


static BTextView* ReadOnlyText(const char* name)
{
    BTextView* view = new BTextView(name, B_WILL_DRAW);
    view->MakeEditable(false);
    view->SetStylable(false);
    view->SetWordWrap(true);
    const float inset = be_plain_font->Size() / 2;
    view->SetInsets(inset, inset, inset, inset);
    view->SetViewUIColor(B_DOCUMENT_BACKGROUND_COLOR);
    view->SetLowUIColor(B_DOCUMENT_BACKGROUND_COLOR);
    return view;
}


ShojiPreviewWindow::ShojiPreviewWindow(BRect frame)
    :
    BWindow(frame, "Preview", B_TITLED_WINDOW_LOOK, B_FLOATING_APP_WINDOW_FEEL, B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS | B_CLOSE_ON_ESCAPE | B_AVOID_FOCUS)
{
    fText = ReadOnlyText("preview:text");
    BScrollView* text = new BScrollView("preview:text scroll", fText, 0, false, true, B_FANCY_BORDER);
    font_height height;
    be_plain_font->GetHeight(&height);
    const float line = ceilf(height.ascent + height.descent + height.leading);
    text->SetExplicitMinSize(BSize(be_plain_font->StringWidth("M") * 24, line * 14));

    BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_SMALL_SPACING)
        .SetInsets(B_USE_SMALL_INSETS)
        .Add(text);
}


void ShojiPreviewWindow::MessageReceived(BMessage* message)
{
    if (message->what != kMsgShow) {
        BWindow::MessageReceived(message);
        return;
    }
    SetTitle(message->GetString("title", "Preview"));
    const sen::note::Document document = sen::note::Split(message->GetString("text", ""));

    sen::note::Style style;
    const std::string font = message->GetString("font", "");
    const size_t first = font.find('|');
    const size_t second = first == std::string::npos ? std::string::npos : font.find('|', first + 1);
    if (second != std::string::npos) {
        style.font = font.substr(0, first);
        style.face = font.substr(first + 1, second - first - 1);
        style.size = atoi(font.c_str() + second + 1);
    }
    style.background = message->GetString("color", "");

    // (the place that is read stays while the look is changed)
    const BPoint at = fText->Bounds().LeftTop();
    if (std::string(fText->Text()) != document.body)
        fText->SetText(document.body.c_str());
    ShojiStyleText(fText, style);
    fText->ScrollTo(at);
}
