/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "JournalView.h"

#include "../../ShojiTemplateOptions.h"

#include <Catalog.h>
#include <TextControl.h>

#include <sen/SenMimeTypes.h>
#include <sen/SenMessages.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "JournalView"


static const char* const kNotesPlugin = "application/x-vnd.sen-plugin.sen-labs.notes-enricher";


JournalView::JournalView() : FormView("Journal View") {
    AddField("dc:title", B_TRANSLATE("Title"));
    AddField("dc:date", B_TRANSLATE("Date"));
    AddField("dc:subject", B_TRANSLATE("Tags"))->SetToolTip(B_TRANSLATE("Each tag becomes a label for this entry."));
    // (last: its row is moved to the end of that of the date)
    AddField("SEN:entryKind", B_TRANSLATE("Kind"));
    AddOption(SHOJI_FIELD_PICK_DAY, "dc:date");
    AddOption(SHOJI_FIELD_ROW_MOVE, "SEN:entryKind");
    AddOption(SHOJI_FIELD_ROW_WITH, "dc:date");
    // (the notes plugin: templates, what follows a changed date or kind, and the settings)
    AddOption(SHOJI_FIELD_NOTE_HELPER, kNotesPlugin);
    EditText();
    // (auto: the plugin keeps its own relations in step; the server does not take them away first)
    BMessage enrich(sen::cmd::kEnrichRefs);
    enrich.AddBool("auto", true);
    BindMessage("dc:subject", enrich, sen::kServerSignature);
    Finish();
}

JournalView::~JournalView()
{
}
