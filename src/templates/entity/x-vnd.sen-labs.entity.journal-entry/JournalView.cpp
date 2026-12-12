/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "JournalView.h"

#include <Catalog.h>
#include <TextControl.h>

#include <sen/SenMimeTypes.h>
#include <sen/SenMessages.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "JournalView"


JournalView::JournalView() : FormView("Journal View") {
    AddField("dc:title", B_TRANSLATE("Title"));
    AddField("dc:date", B_TRANSLATE("Date"));
    AddField("SEN:entryKind", B_TRANSLATE("Kind"));
    AddField("dc:subject", B_TRANSLATE("Tags"))->SetToolTip(B_TRANSLATE("Each tag is a label of the entry."));
    AddField("META:TYPE", B_TRANSLATE("Semantic Type"));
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
