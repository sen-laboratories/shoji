/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include "../../FormColumns.h"

/**
 * The template for references (entity/x-vnd.sen-labs.entity.reference): a work (a paper, a book, a report) as the bibliography of another work names it, one Reference for
 * the work however many files carry it (a preprint, the accepted manuscript, the version of record). A form of two columns: the attributes on the left (title, where and when it
 * was published, the identifiers, the abstract, the places to read it, what the sources say of it), the lists on the right (the authors, the topics, and the publications, the files
 * of the work that are on this computer). The picture is the thumbnail that Paperboy makes of the title page.
 */
class ReferenceView : public FormColumns {
    public:
        ReferenceView();
        virtual ~ReferenceView();
};
