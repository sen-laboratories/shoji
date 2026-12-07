/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <Entry.h>
#include <String.h>

/**
 * The abstract of a work is a file of its own that describes it (the relation Description with the kind abstract, one per language), read from the relation attribute of the
 * work, the file resolved by the SEN server. The form shows its text in one read-only field; the label of the field opens the file.
 */
namespace shoji {

/** the name of the field of a template that shows the abstract (no attribute of the file) */
inline constexpr char kAbstractField[] = "abstract";

/** whether a change of this attribute of the work changes its abstracts */
bool        IsDescriptionsAttribute(const char* attribute);

/** the abstract file of @p work, in the language that the user prefers if there are several; false if there is none */
bool        FindAbstract(const entry_ref& work, entry_ref* abstract);

/**
 * The abstract of @p work as one line of text: that of its abstract file, else the attribute `dc:description` that a work made by an earlier version still has; empty if there
 * is neither.
 */
BString     ReadAbstract(const entry_ref& work);

}	// namespace shoji
