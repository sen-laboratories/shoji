/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include "FormView.h"

/** The settings of a context: what it is, who may see it, and when it switches on by itself. */
class ContextView : public FormView {
    public:
                        ContextView();
        virtual        ~ContextView();
};
