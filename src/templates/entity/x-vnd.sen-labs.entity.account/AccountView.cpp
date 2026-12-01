/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "AccountView.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "AccountView"


AccountView::AccountView() : FormView("Account View") {
    // the name of the account on its service (the handle) and the service (the home page of it as an IRI: https://bsky.app); the page of the account is where it can be seen
    AddField("foaf:accountName", B_TRANSLATE("Account name"));
    AddField("foaf:accountServiceHomepage", B_TRANSLATE("Service"));
    AddField("foaf:accountProfilePage", B_TRANSLATE("Profile"));
    AddField("dc:description", B_TRANSLATE("Description"));
    AddField("META:TYPE", B_TRANSLATE("Semantic Type"));
    Finish();
}

AccountView::~AccountView()
{
}
