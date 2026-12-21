/**
 * @file   llpanelloginlistener.cpp
 * @brief  Commit the live Log In button through LEAP.
 *
 * $LicenseInfo:firstyear=2009&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "llpanelloginlistener.h"

#include "llbutton.h"
#include "llstartup.h"
#include "llviewerwindow.h"
#include "llview.h"

namespace
{
    bool is_login_label(const std::string& label)
    {
        std::string lower = label;
        LLStringUtil::toLower(lower);
        return lower == "log in";
    }

}

void LLPanelLoginListener::registerCommands()
{
    add("commitLogin",
        "Commit the live enabled Log In button while the viewer waits for login.",
        &LLPanelLoginListener::commitLogin,
        llsd::map("reply", LLSD()));
}

LLPanelLoginListener::LLPanelLoginListener(FSPanelLogin* instance):
    LLEventAPI("LLPanelLogin", "Access to the live login panel")
{
    (void)instance;
    registerCommands();
}

LLPanelLoginListener::LLPanelLoginListener(LLPanelLogin* instance):
    LLEventAPI("LLPanelLogin", "Access to the live login panel")
{
    (void)instance;
    registerCommands();
}

void LLPanelLoginListener::commitLogin(const LLSD& data) const
{
    Response response(LLSD(), data);
    const EStartupState state = LLStartUp::getStartupState();
    response["startup_state"] = LLStartUp::getStartupStateString();

    if (state != STATE_LOGIN_WAIT)
    {
        if (state > STATE_LOGIN_WAIT)
        {
            response["result"] = "rejected";
            response["reason"] = "login in progress";
            return;
        }
        response["result"] = "rejected";
        response["reason"] = "login panel is not waiting";
        return;
    }

    if (!gViewerWindow)
    {
        response["result"] = "rejected";
        response["reason"] = "login panel is unavailable";
        return;
    }

    LLView* holder = gViewerWindow->getLoginPanelHolder();
    LLButton* button = holder ? holder->findChild<LLButton>("connect_btn") : nullptr;
    if (!button)
    {
        response["result"] = "rejected";
        response["reason"] = "login button is unavailable";
        return;
    }

    const std::string label = button->getLabelUnselected();
    response["label"] = label;
    response["enabled"] = button->getEnabled();
    if (!is_login_label(label))
    {
        response["result"] = "rejected";
        response["reason"] = "login validation failed";
        return;
    }
    if (!button->getEnabled())
    {
        response["result"] = "rejected";
        response["reason"] = "login validation failed";
        return;
    }

    button->onCommit();
    response["result"] = "completed";
    response["startup_state"] = LLStartUp::getStartupStateString();
}
