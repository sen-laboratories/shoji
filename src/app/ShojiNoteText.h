/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <string>

#include <Entry.h>
#include <Messenger.h>
#include <TextView.h>

#include <sen/SenNoteStyle.h>

class BMessageRunner;

/** the text of @p view in the font, size and background that @p style says (what it does not say: the usual ones); the colour of the letters is told by the background */
void ShojiStyleText(BTextView* view, const sen::note::Style& style);

/**
 * The text of a Markdown note, edited below its form. The front matter of the file is not shown in the text: the window shows its keys in a list above it, which changes it through
 * SetFront(). Both are written into the file in place (its attributes stay),
 * a moment after the typing stopped, when the view or the window is left, and with Command-S. It is never written over a text that others changed meanwhile: Save() says so.
 */
class ShojiNoteText : public BTextView {
    public:
                            ShojiNoteText(const entry_ref& file);
        virtual             ~ShojiNoteText();

        /** the note was renamed: it is read from and written to @p file */
        void                SetFile(const entry_ref& file) { fFile = file; }

        /** reads the file; its text is what Revert() goes back to, until others write another one */
        status_t            Load();
        /** true if the view has a text that the file does not have */
        bool                IsDirty() const;
        /** true if the text differs from what Revert() would put back */
        bool                HasChangesSinceOpen() const;
        /** writes the text: B_OK (also if there was nothing to write), B_BUSY if the file was changed by others (nothing is written), else the error */
        status_t            Save();
        /** the file was written by others: takes its text if the view has no change of its own. B_BUSY if both changed. */
        status_t            FileChanged();
        /** the view shows the text of the file again */
        void                TakeFileText();
        /** the next Save() writes the text of the view over what others wrote */
        void                KeepMyText();
        /** puts back what the text was before it was edited here, into the file too */
        status_t            Revert();

        /** the front matter with its dashes, empty without */
        const std::string&  Front() const { return fFront; }
        /** another front matter, as a change of the person: stored with the text */
        void                SetFront(const std::string& front);
        /** the whole note as it is here: front matter and text */
        std::string         Note() const;
        /** another front matter and text (a template that was applied), as a change of the person */
        void                SetNote(const std::string& note);

        /** told to @p target: kMsgEdited when the text was changed, kMsgSave when it is time to store it */
        void                SetTarget(const BMessenger& target) { fTarget = target; }

        static const uint32 kMsgEdited = 'SHte';
        static const uint32 kMsgSave = 'SHts';

        virtual void        InsertText(const char* text, int32 length, int32 offset, const text_run_array* runs);
        virtual void        DeleteText(int32 start, int32 finish);
        virtual void        MakeFocus(bool focus = true);
        virtual void        AttachedToWindow();

    private:
        status_t            _Read(std::string* front, std::string* body) const;
        status_t            _Write(const std::string& text);
        void                _Show(const std::string& body);
        void                _Edited();
        /** the font and background that the front matter says for the text (SenNoteStyle.h) */
        void                _ApplyStyle();

        entry_ref           fFile;
        BMessenger          fTarget;
        BMessageRunner*     fRunner;        // stores the text a moment after the typing stopped
        std::string         fStored;        // the text of the file (without front matter) as it was read or written last
        std::string         fOpened;        // and as it was before it was edited here (what Revert() puts back)
        std::string         fFront;         // the front matter as it is here
        std::string         fStoredFront;   // as the file has it
        std::string         fOpenedFront;
        bool                fLoaded;
        bool                fShowing;       // the view sets the text itself: no change of the person
        sen::note::Style    fStyle;         // as it is applied
        bool                fStyled;        // a style was applied
};
