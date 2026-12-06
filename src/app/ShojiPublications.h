/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Bitmap.h>
#include <Entry.h>
#include <String.h>

#include <vector>

/**
 * The publications of a work: the files that are a version of it (the Publication relation, schema:exampleOfWork, stored at the Reference and at the file), read from the relation
 * attribute of the Reference, the files resolved by the SEN server. The list is read-only here: Paperboy relates a file when it enriches it.
 */
namespace shoji {

struct PublicationEntry {
    PublicationEntry() : icon(NULL) {}

    BString     name;       // the name of the file
    BString     stage;      // "preprint", "accepted manuscript", "version of record", "" if it is not known
    BString     id;         // the SEN:ID of the file
    entry_ref   file;
    BBitmap*    icon;       // the icon of the file, owned by the one who reads; NULL if there is none
};

/** `SEN:REL:x-vnd.sen-labs.relation.example-of-work`: the attribute of the Reference that has the relations */
BString     PublicationsAttribute();
/** whether a change of this attribute of the Reference changes the publications */
bool        IsPublicationsAttribute(const char* attribute);

/** the publications of the Reference, with their icons of @p iconSize pixels (a file that cannot be found any more is left out) */
void        ReadPublications(const entry_ref& reference, float iconSize, std::vector<PublicationEntry>* publications);

}	// namespace shoji
