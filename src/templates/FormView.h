/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Message.h>
#include <GridView.h>

class BTextControl;

/**
 * The base of the templates that are a form: one field below the other, each with its label, in a grid of two columns (the labels, the fields): the labels are as
 * wide as the widest so that the fields start at the same place and line up. The fields are named after the attributes that they show (Shoji finds them by that name). Add the fields, then call Finish().
 */
class FormView : public BGridView {
    public:
                        FormView(const char* name);
                        FormView(BMessage* archive);
        virtual        ~FormView();

        /** a form inside another view of a template (the form of a place below its map) is restored from the archive of the template as itself */
        static BArchivable* Instantiate(BMessage* archive);

        BTextControl*   AddField(const char* attribute, const char* label);
        /** a row with a view of any kind in place of the text field (the accounts of a person): the view is named @p name, which is how Shoji finds it */
        void            AddView(const char* label, BView* view);
        /**
         * A row of several controls whose label stands beside the middle of them, as that of a text field does (AddView() sets it at the top, for a view of several lines).
         * The label is named @p name + ":label".
         */
        void            AddControls(const char* name, const char* label, BView* view);
        /** nothing to do now that the grid sets the widths, kept so that a template says where it ends */
        void            Finish();
        /** the file is a text: the window puts an editor for it below the form */
        void            EditText() { fEditText = true; }
        /** @p message is sent to the application @p target whenever @p attribute was stored, with the file as `refs` */
        void            BindMessage(const char* attribute, const BMessage& message, const char* target);
        /** what the template asks of the window (ShojiTemplateOptions.h): a string option, which may be added several times */
        void            AddOption(const char* name, const char* value) { fOptions.AddString(name, value); }
        virtual status_t Archive(BMessage* into, bool deep = true) const;

    private:
        int32           fRows;
        bool            fEditText;
        BMessage        fBindings;      // the bound messages, field SHOJI_FIELD_ON_COMMIT
        BMessage        fOptions;
};
