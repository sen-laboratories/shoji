/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "AccountView.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "AccountView"


AccountView::AccountView() : FormView("Account View") {
    // the service (from the list of the ontology: shown by its name, stored as its home page, https://bsky.app; another one as the address of its server) and the name of the account
    // on it (the handle). The page of the account is made from both by Robin, the person enricher (Shoji asks it when one of them is changed): it is not written by hand.
    AddField("foaf:accountServiceHomepage", B_TRANSLATE("Service"));
    AddField("foaf:accountName", B_TRANSLATE("Handle"));
    AddField("dc:description", B_TRANSLATE("Description"));
    AddField("META:TYPE", B_TRANSLATE("Semantic Type"));
    Finish();
}

AccountView::~AccountView()
{
}
