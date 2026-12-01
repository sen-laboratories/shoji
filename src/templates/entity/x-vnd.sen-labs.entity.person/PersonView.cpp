/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "PersonView.h"
#include "../../../app/ShojiAccountsView.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "PersonView"


PersonView::PersonView() : FormView("Person View") {
    AddField("foaf:name", B_TRANSLATE("Full name"));
    AddField("foaf:givenName", B_TRANSLATE("Given name"));
    AddField("foaf:familyName", B_TRANSLATE("Family name"));
    // the nickname is the attribute of People (META:nickname, the same for the Contact): a short name of the person; the accounts on the net are Accounts that the person holds
    AddField("META:nickname", B_TRANSLATE("Nickname"));
    // the accounts of the person on the net (Account relation; the view is named after the relation and is filled by the window)
    AddView(B_TRANSLATE("Accounts"), new ShojiAccountsView("accounts"));
    AddField("schema:jobTitle", B_TRANSLATE("Job title"));
    AddField("schema:worksFor", B_TRANSLATE("Company"));
    AddField("schema:homeLocation", B_TRANSLATE("Location"));
    AddField("foaf:mbox", B_TRANSLATE("E-Mail"));
    AddField("foaf:phone", B_TRANSLATE("Phone"));
    AddField("foaf:homepage", B_TRANSLATE("Homepage"));
    AddField("schema:birthDate", B_TRANSLATE("Birthday"));
    // Groups (Family, Friends...): a list attribute, so the text field is replaced by the control for lists when the file is shown
    AddField("vcard:category", B_TRANSLATE("Groups"));
    AddField("dc:description", B_TRANSLATE("Description"));
    AddField("vivo:orcidId", B_TRANSLATE("ORCID"));
    // where else the person is known (ORCID, Wikidata...), a list of IRIs; the photo's credit and license as the source asks to say them
    AddField("schema:sameAs", B_TRANSLATE("Same as"));
    AddField("schema:creditText", B_TRANSLATE("Photo credit"));
    AddField("schema:license", B_TRANSLATE("Photo license"));
    AddField("META:TYPE", B_TRANSLATE("Semantic Type"));
    Finish();
}

PersonView::~PersonView()
{
}
