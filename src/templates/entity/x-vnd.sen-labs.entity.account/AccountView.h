/*
 * SPDX-License-Identifier: MIT
 * SPDX-FileCopyrightText: 2026 SEN Labs e.U.
 */
#pragma once

#include "../../FormView.h"

/**
 * The template for accounts (entity/x-vnd.sen-labs.entity.account): an account of a person on a service on the net (FOAF OnlineAccount): its name (the handle), the service and the page of
 * the account. The labels of the service and the page are links, as the homepage of a person is.
 */
class AccountView : public FormView {
    public:
        AccountView();
        virtual ~AccountView();
};
