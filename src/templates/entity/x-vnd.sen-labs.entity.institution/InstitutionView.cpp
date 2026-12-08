/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "InstitutionView.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "InstitutionView"


InstitutionView::InstitutionView() : FormColumns("Institution View") {
    // names of institutions and their addresses are long: room for them, with the font of the user
    SetMinFieldWidth(be_plain_font->Size() * 20);

    // who it is: the name and the ROR id (bare, the key by which a paper finds its institution)
    AddField("foaf:name", B_TRANSLATE("Full name"));
    AddField("dc:identifier", B_TRANSLATE("ROR"));
    // how to reach it, and where it is (the labels of the homepage, the e-mail address and the city are links; the city is looked up as a place)
    AddField("foaf:homepage", B_TRANSLATE("Homepage"));
    AddField("foaf:mbox", B_TRANSLATE("E-Mail"));
    AddField("foaf:phone", B_TRANSLATE("Phone"));
    AddField("schema:addressLocality", B_TRANSLATE("City"));
    AddField("schema:addressCountry", B_TRANSLATE("Country"));
    // what it works on: a description, and how much it published and how often that was cited, when it was enriched
    AddField("dc:description", B_TRANSLATE("Description"));
    AddField("SEN:worksCount", B_TRANSLATE("Works"));
    AddField("SEN:citationCount", B_TRANSLATE("Citations"));
    AddField("META:TYPE", B_TRANSLATE("Semantic Type"));

    // the lists, top to bottom: the other names (the acronym, names in other languages), the kind (a university that funds research is Education and Funder; the values
    // are offered), the topics it works on most (OpenAlex) and where else it is known (ROR, Wikidata, Wikipedia: IRIs); their fields become the control for lists when
    // the file is shown
    AddList("schema:alternateName", B_TRANSLATE("Other names"));
    AddList("SEN:institutionType", B_TRANSLATE("Institution Type"));
    AddList("dc:subject", B_TRANSLATE("Topics"));
    AddList("schema:sameAs", B_TRANSLATE("Same as"));
}

InstitutionView::~InstitutionView()
{
}
