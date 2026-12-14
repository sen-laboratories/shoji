/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ShojiNoteText.h"

#include <algorithm>

#include <File.h>
#include <Font.h>
#include <Message.h>
#include <MessageRunner.h>

#include <sen/SenNote.h>

#include "ShojiFontControl.h"

// the typing has stopped for this long: the text is stored
static const bigtime_t kSaveDelay = 3000000;
static const off_t kMaxNoteSize = 8 * 1024 * 1024;


ShojiNoteText::ShojiNoteText(const entry_ref& file)
    :
    BTextView("note:text", B_WILL_DRAW | B_NAVIGABLE),
    fFile(file),
    fRunner(NULL),
    fLoaded(false),
    fShowing(false),
    fStyled(false)
{
    SetStylable(false);
    SetWordWrap(true);
    SetDoesUndo(true);
    const float inset = be_plain_font->Size() / 2;
    SetInsets(inset, inset, inset, inset);
}


ShojiNoteText::~ShojiNoteText()
{
    delete fRunner;
}


status_t ShojiNoteText::_Read(std::string* front, std::string* body) const
{
    BFile file(&fFile, B_READ_ONLY);
    off_t size = 0;
    status_t status = file.InitCheck();
    if (status == B_OK)
        status = file.GetSize(&size);
    if (status != B_OK)
        return status;
    if (size > kMaxNoteSize)
        return B_NO_MEMORY;
    std::string text(size, '\0');
    if (size > 0 && file.ReadAt(0, &text[0], size) != (ssize_t)size)
        return B_IO_ERROR;
    const sen::note::Document document = sen::note::Split(text);
    if (front != NULL)
        *front = document.front;
    *body = document.body;
    return B_OK;
}


// in place, so that the file stays the one it is, with its attributes: written first and cut afterwards
status_t ShojiNoteText::_Write(const std::string& text)
{
    BFile file(&fFile, B_WRITE_ONLY);
    status_t status = file.InitCheck();
    if (status != B_OK)
        return status;
    const ssize_t written = text.empty() ? 0 : file.WriteAt(0, text.data(), text.size());
    if (written < 0)
        return (status_t)written;
    if (written != (ssize_t)text.size())
        return B_DEVICE_FULL;
    return file.SetSize(text.size());
}


void ShojiStyleText(BTextView* view, const sen::note::Style& style)
{
    BFont font(be_plain_font);
    ShojiSetFont(&font, style.font, style.face);
    if (style.size > 0)
        font.SetSize(style.size);

    int red = 0, green = 0, blue = 0;
    rgb_color text = ui_color(B_DOCUMENT_TEXT_COLOR);
    if (sen::note::ParseColor(style.background, &red, &green, &blue)) {
        const rgb_color paper = make_color(red, green, blue);
        view->SetViewColor(paper);
        view->SetLowColor(paper);
        // (the colour of the text is told by the paper, not by the theme of the system)
        text = (red * 299 + green * 587 + blue * 114) / 1000 > 128 ? make_color(30, 30, 30) : make_color(235, 235, 235);
    } else {
        view->SetViewUIColor(B_DOCUMENT_BACKGROUND_COLOR);
        view->SetLowUIColor(B_DOCUMENT_BACKGROUND_COLOR);
    }
    view->SetFontAndColor(&font, B_FONT_ALL, &text);
    view->Invalidate();
}


// only the text is styled: the front matter is shown as properties above it, as the rest of the window
void ShojiNoteText::_ApplyStyle()
{
    const sen::note::Style style = sen::note::StyleOf(fFront);
    if (style.IsEmpty() && !fStyled)
        return;
    fStyle = style;
    fStyled = !style.IsEmpty();
    ShojiStyleText(this, style);
}


void ShojiNoteText::AttachedToWindow()
{
    BTextView::AttachedToWindow();
    // (the view takes the colours of the system when it is attached)
    fStyled = fStyled || !sen::note::StyleOf(fFront).IsEmpty();
    _ApplyStyle();
}


void ShojiNoteText::_Show(const std::string& body)
{
    int32 start = 0, finish = 0;
    GetSelection(&start, &finish);
    fShowing = true;
    SetText(body.data(), body.size());
    fShowing = false;
    // (a new note has the cursor at its end, where one writes on; a text that is read again keeps the place)
    if (fLoaded)
        Select(std::min(start, TextLength()), std::min(finish, TextLength()));
    else
        Select(TextLength(), TextLength());
}


status_t ShojiNoteText::Load()
{
    std::string front, body;
    const status_t status = _Read(&front, &body);
    if (status != B_OK) {
        MakeEditable(false);
        return status;
    }
    fStored = body;
    fFront = fStoredFront = front;
    // (as for the attributes: what the file had when it was read is what Revert goes back to; what others write is not taken back)
    fOpened = body;
    fOpenedFront = front;
    _Show(body);
    _ApplyStyle();
    fLoaded = true;
    return B_OK;
}


bool ShojiNoteText::IsDirty() const
{
    return fLoaded && (fStored != Text() || fStoredFront != fFront);
}


bool ShojiNoteText::HasChangesSinceOpen() const
{
    return fLoaded && (fOpened != Text() || fOpenedFront != fFront);
}


status_t ShojiNoteText::Save()
{
    delete fRunner;
    fRunner = NULL;
    if (!IsDirty() || !IsEditable())
        return B_OK;
    std::string front, body;
    status_t status = _Read(&front, &body);
    if (status != B_OK)
        return status;
    if (body != fStored || front != fStoredFront)
        return B_BUSY;
    sen::note::Document document;
    document.front = fFront;
    document.body = Text();
    status = _Write(sen::note::Join(document));
    if (status == B_OK) {
        fStored = document.body;
        fStoredFront = document.front;
    }
    return status;
}


status_t ShojiNoteText::FileChanged()
{
    std::string front, body;
    if (!fLoaded || _Read(&front, &body) != B_OK || (body == fStored && front == fStoredFront))
        return B_OK;
    if (IsDirty() && (body != Text() || front != fFront))
        return B_BUSY;
    fStored = fOpened = body;
    fFront = fStoredFront = fOpenedFront = front;
    if (body != Text())
        _Show(body);
    if (!(sen::note::StyleOf(fFront) == fStyle))
        _ApplyStyle();
    return B_OK;
}


void ShojiNoteText::TakeFileText()
{
    delete fRunner;
    fRunner = NULL;
    Load();
}


void ShojiNoteText::KeepMyText()
{
    std::string front, body;
    if (_Read(&front, &body) == B_OK) {
        fStored = fOpened = body;
        fStoredFront = fOpenedFront = front;
    }
}


status_t ShojiNoteText::Revert()
{
    delete fRunner;
    fRunner = NULL;
    if (!fLoaded)
        return B_OK;
    _Show(fOpened);
    fFront = fOpenedFront;
    _ApplyStyle();
    // (compared to the file as it is now)
    std::string front, body;
    if (_Read(&front, &body) == B_OK) {
        fStored = body;
        fStoredFront = front;
    }
    return Save();
}


void ShojiNoteText::SetFront(const std::string& front)
{
    if (!fLoaded || front == fFront)
        return;
    fFront = front;
    if (!(sen::note::StyleOf(fFront) == fStyle))
        _ApplyStyle();
    _Edited();
}


std::string ShojiNoteText::Note() const
{
    sen::note::Document document;
    document.front = fFront;
    document.body = Text();
    return sen::note::Join(document);
}


void ShojiNoteText::SetNote(const std::string& note)
{
    if (!fLoaded || !IsEditable())
        return;
    const sen::note::Document document = sen::note::Split(note);
    fFront = document.front;
    if (document.body != Text()) {
        // (replaced as a change of the person, which can be undone)
        SelectAll();
        Delete();
        Insert(document.body.data(), document.body.size());
        Select(TextLength(), TextLength());
        ScrollToSelection();
    }
    if (!(sen::note::StyleOf(fFront) == fStyle))
        _ApplyStyle();
    _Edited();
}


void ShojiNoteText::_Edited()
{
    if (fShowing || !fLoaded)
        return;
    delete fRunner;
    BMessage save(kMsgSave);
    fRunner = new BMessageRunner(fTarget, &save, kSaveDelay, 1);
    fTarget.SendMessage(kMsgEdited);
}


void ShojiNoteText::InsertText(const char* text, int32 length, int32 offset, const text_run_array* runs)
{
    BTextView::InsertText(text, length, offset, runs);
    _Edited();
}


void ShojiNoteText::DeleteText(int32 start, int32 finish)
{
    BTextView::DeleteText(start, finish);
    _Edited();
}


void ShojiNoteText::MakeFocus(bool focus)
{
    BTextView::MakeFocus(focus);
    if (!focus && IsDirty())
        fTarget.SendMessage(kMsgSave);
}
