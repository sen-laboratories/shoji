/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#include "ReferenceView.h"
#include <Catalog.h>

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "ReferenceView"


ReferenceView::ReferenceView() : FormColumns("Reference View") {
    // what the work is: the title, where and when it was published
    AddField("dc:title", B_TRANSLATE("Title"));
    AddField("dcterms:isPartOf", B_TRANSLATE("Published in"));
    AddField("dc:publisher", B_TRANSLATE("Publisher"));
    AddField("dc:date", B_TRANSLATE("Date"));
    AddField("dc:type", B_TRANSLATE("Kind of work"));
    AddField("dc:language", B_TRANSLATE("Language"));
    // the identifiers, by which a work that is cited is found again (the DOI is bare, as the sources give it)
    AddField("dc:identifier", B_TRANSLATE("DOI"));
    AddField("SEN:arxivId", B_TRANSLATE("arXiv"));
    AddField("SEN:openAlexId", B_TRANSLATE("OpenAlex"));
    // what it says, and the places to read it
    // (the abstract is a file of its own that the window reads, see shoji::kAbstractField)
    AddField("abstract", B_TRANSLATE("Abstract"));
    AddField("schema:url", B_TRANSLATE("Source"));
    AddField("schema:contentUrl", B_TRANSLATE("Full text"));
    AddField("SEN:oaStatus", B_TRANSLATE("Open access"));
    AddField("SEN:citationCount", B_TRANSLATE("Citations"));
    AddField("dcterms:bibliographicCitation", B_TRANSLATE("Cited as"));
    AddField("META:TYPE", B_TRANSLATE("Semantic Type"));

    // the lists, top to bottom: the authors (their names, as the sources give them; the Authorship relations lead to their Person files), the topics, and the publications (the
    // Publication relation: the window puts the list of the files in the place of this field)
    AddList("dc:creator", B_TRANSLATE("Authors"));
    AddList("dc:subject", B_TRANSLATE("Topics"));
    AddList("publications", B_TRANSLATE("Publications"));
}

ReferenceView::~ReferenceView()
{
}
