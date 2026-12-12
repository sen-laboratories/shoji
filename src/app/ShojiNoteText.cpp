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

// the typing has stopped for this long: the text is stored
static const bigtime_t kSaveDelay = 3000000;
static const off_t kMaxNoteSize = 8 * 1024 * 1024;


ShojiNoteText::ShojiNoteText(const entry_ref& file)
    :
    BTextView("note:text", B_WILL_DRAW | B_NAVIGABLE),
    fFile(file),
    fRunner(NULL),
    fLoaded(false),
    fShowing(false)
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
    std::string body;
    const status_t status = _Read(NULL, &body);
    if (status != B_OK) {
        MakeEditable(false);
        return status;
    }
    fStored = body;
    // (as for the attributes: what the file had when it was read is what Revert goes back to; what others write is not taken back)
    fOpened = body;
    _Show(body);
    fLoaded = true;
    return B_OK;
}


bool ShojiNoteText::IsDirty() const
{
    return fLoaded && fStored != Text();
}


bool ShojiNoteText::HasChangesSinceOpen() const
{
    return fLoaded && fOpened != Text();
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
    if (body != fStored)
        return B_BUSY;
    sen::note::Document document;
    document.front = front;
    document.body = Text();
    status = _Write(sen::note::Join(document));
    if (status == B_OK)
        fStored = document.body;
    return status;
}


status_t ShojiNoteText::FileChanged()
{
    std::string body;
    if (!fLoaded || _Read(NULL, &body) != B_OK || body == fStored)
        return B_OK;
    if (IsDirty() && body != Text())
        return B_BUSY;
    fStored = fOpened = body;
    if (body != Text())
        _Show(body);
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
    std::string body;
    if (_Read(NULL, &body) == B_OK)
        fStored = fOpened = body;
}


status_t ShojiNoteText::Revert()
{
    delete fRunner;
    fRunner = NULL;
    if (!fLoaded)
        return B_OK;
    _Show(fOpened);
    // (compared to the file as it is now)
    std::string body;
    if (_Read(NULL, &body) == B_OK)
        fStored = body;
    return Save();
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
