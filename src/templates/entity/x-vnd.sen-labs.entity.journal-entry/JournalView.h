/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include "../../FormView.h"

/**
 * The template for journal entries (entity/x-vnd.sen-labs.entity.journal-entry, a Markdown note): the title, the day the entry is about, its kind (log, reflection, plan) and its tags,
 * and below them the text of the note. When the tags are stored the SEN server is asked to enrich the file: the notes plugin makes its labels from them.
 */
class JournalView : public FormView {
    public:
        JournalView();
        virtual ~JournalView();
};
