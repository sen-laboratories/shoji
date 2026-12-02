/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "PersonView.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "PersonView"


PersonView::PersonView() : FormColumns("Person View") {
    AddField("foaf:name", B_TRANSLATE("Full name"));
    // (first and last name are understood everywhere; the attributes are those of FOAF, givenName and familyName)
    AddField("foaf:givenName", B_TRANSLATE("First name"));
    AddField("foaf:familyName", B_TRANSLATE("Last name"));
    // the nickname is the attribute of People (META:nickname, the same for the Contact): a short name of the person; the accounts on the net are Accounts that the person holds
    AddField("META:nickname", B_TRANSLATE("Nickname"));
    AddField("schema:jobTitle", B_TRANSLATE("Job title"));
    AddField("schema:worksFor", B_TRANSLATE("Company"));
    AddField("schema:homeLocation", B_TRANSLATE("Location"));
    AddField("foaf:mbox", B_TRANSLATE("E-Mail"));
    AddField("foaf:phone", B_TRANSLATE("Phone"));
    AddField("foaf:homepage", B_TRANSLATE("Homepage"));
    AddField("schema:birthDate", B_TRANSLATE("Birthday"));
    AddField("dc:description", B_TRANSLATE("Description"));
    AddField("vivo:orcidId", B_TRANSLATE("ORCID"));
    // the photo's credit and license as the source asks to say them
    AddField("schema:creditText", B_TRANSLATE("Photo credit"));
    AddField("schema:license", B_TRANSLATE("Photo license"));
    AddField("META:TYPE", B_TRANSLATE("Semantic Type"));

    // the lists, top to bottom: the accounts on the net (the Account relation: the window puts the list of accounts in the place of this field), the groups (Family,
    // Friends...) and where else the person is known (ORCID, Wikidata...); the attributes are lists, so their fields become the control for lists when the file is shown
    AddList("accounts", B_TRANSLATE("Accounts"));
    AddList("vcard:category", B_TRANSLATE("Groups"));
    AddList("schema:sameAs", B_TRANSLATE("Same as"));
}

PersonView::~PersonView()
{
}
