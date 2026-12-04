/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include <String.h>
#include <Url.h>

namespace shoji {

/**
 * Whether a value of a list is an address that a double click opens, as people write it: with its scheme (`https://`, `http://`, `mailto:`, `ftp://`) or beginning with `www.`
 * (opened as `https://www.…`). A value that is not one (an ORCID iD, a word, a text with a space) is not opened. @p link gets the address to open.
 */
inline bool
AddressOf(const char* text, BString* link)
{
    BString value(text);
    value.Trim();
    if (value.IsEmpty() || value.FindFirst(' ') >= 0)
        return false;
    BString lower(value);
    lower.ToLower();
    if (lower.StartsWith("www."))
        value.Prepend("https://");
    else if (!lower.StartsWith("http://") && !lower.StartsWith("https://") && !lower.StartsWith("mailto:") && !lower.StartsWith("ftp://"))
        return false;
    BUrl url(value.String(), true);
    if (!url.IsValid())
        return false;
    *link = value;
    return true;
}

}   // namespace shoji
