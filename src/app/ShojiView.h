/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2024-2026 SEN Labs e.U.
 */
#pragma once

#include <View.h>

#include "ShojiAttributes.h"

class ShojiView
{
    public:
                            ShojiView() : fView(NULL), fType(NULL), fPictureScale(1), fEditsText(false) {}
        virtual            ~ShojiView() {}

        virtual BView*      GetView() { return fView; }
        virtual const char* GetType() { return fType; }
        /** how large the picture beside the form is shown, 1 is the usual size (a template says so: SHOJI_FIELD_PICTURE_SCALE) */
        float               PictureScale() const { return fPictureScale; }
        /** the template asks for an editor of the text of the file below the form */
        bool                EditsText() const { return fEditsText; }
        /** the messages that the template bound to attributes (SHOJI_FIELD_ON_COMMIT) */
        const BMessage&     Bindings() const { return fBindings; }
        /** the archive of the template: what else it asks of the window (ShojiTemplateOptions.h) */
        const BMessage&     Options() const { return fOptions; }
        virtual bool        IsValid() { return fView != NULL; }
        virtual status_t    Initialize() { return B_OK; }
        // shows the attributes of the MIME type; values holds the text of those that the file has (field per name)
        virtual status_t    Populate(const ShojiAttributeList& attrs, const BMessage* values) { return B_ERROR; }

    protected:
        BView*      fView;
        const char* fType;
        float       fPictureScale;
        bool        fEditsText;
        BMessage    fBindings;
        BMessage    fOptions;
};
