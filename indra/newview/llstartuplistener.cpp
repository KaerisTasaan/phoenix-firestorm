/**
 * @file   llstartuplistener.cpp
 * @author Nat Goodspeed
 * @date   2009-12-08
 * @brief  Implementation for llstartuplistener.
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

// Precompiled header
#include "llviewerprecompiledheaders.h"
// associated header
#include "llstartuplistener.h"
// STL headers
// std headers
// external library headers
// other Linden headers
#include "llcallbacklist.h"
#include "llleapdisconnect.h"
#include "llstartup.h"
#include "lltimer.h"
#include "stringize.h"

LLStartupListener::LLStartupListener(/* LLStartUp* instance */):
    LLEventAPI("LLStartUp", "Access e.g. LLStartup::postStartupState()") /* ,
    mStartup(instance) */
{
    add("postStartupState", "Refresh \"StartupState\" listeners with current startup state",
        &LLStartupListener::postStartupState);
    add("getStateTable", "Reply with array of EStartupState string names",
        &LLStartupListener::getStateTable);
    add("getStartupState",
        "Reply with the current startup state string.",
        &LLStartupListener::getStartupState,
        llsd::map("reply", LLSD()));
    add("waitReady",
        "Wait until the viewer reports STATE_STARTED. Optional timeout_seconds defaults to 120.",
        &LLStartupListener::waitReady,
        llsd::map("reply", LLSD()));
}

void LLStartupListener::postStartupState(const LLSD&) const
{
    LLStartUp::postStartupState();
}

void LLStartupListener::getStateTable(const LLSD& event) const
{
    Response response(LLSD(), event);

    // This relies on our knowledge that STATE_STARTED is the very last
    // EStartupState value. If that ever stops being true, we're going to lie
    // without realizing it. I can think of no reliable way to test whether
    // the enum has been extended *beyond* STATE_STARTED. We could, of course,
    // test whether stuff has been inserted before it, by testing its
    // numerical value against the constant value as of the last time we
    // looked; but that's pointless, as values inserted before STATE_STARTED
    // will continue to work fine. The bad case is if new symbols get added
    // *after* it.
    LLSD table;
    // note <= comparison: we want to *include* STATE_STARTED.
    for (LLSD::Integer istate{0}; istate <= LLSD::Integer(STATE_STARTED); ++istate)
    {
        table.append(LLStartUp::startupStateToString(EStartupState(istate)));
    }
    response["table"] = table;
}

void LLStartupListener::getStartupState(const LLSD& event) const
{
    Response response(LLSD(), event);
    response["result"] = "completed";
    response["startup_state"] = LLStartUp::getStartupStateString();
    response["disconnected"] = leapViewerDisconnected();
}

void LLStartupListener::waitReady(const LLSD& event) const
{
    auto response = std::make_shared<Response>(LLSD(), event);
    F64 timeout = 120.0;
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }

    if (event.has("timeout_seconds"))
    {
        timeout = event["timeout_seconds"].asReal();
        if (timeout <= 0.0)
        {
            (*response)["result"] = "rejected";
            (*response)["reason"] = "timeout_seconds must be greater than zero";
            return;
        }
    }

    if (LLStartUp::getStartupState() == STATE_STARTED)
    {
        (*response)["result"] = "completed";
        (*response)["startup_state"] = LLStartUp::getStartupStateString();
        return;
    }

    const F64 deadline = LLTimer::getElapsedSeconds() + timeout;
    doOnIdleRepeating([response, deadline]()
    {
        if (leapRejectIfDisconnected(*response))
        {
            return true;
        }
        (*response)["startup_state"] = LLStartUp::getStartupStateString();
        if (LLStartUp::getStartupState() == STATE_STARTED)
        {
            (*response)["result"] = "completed";
            return true;
        }
        if (LLTimer::getElapsedSeconds() >= deadline)
        {
            (*response)["result"] = "rejected";
            (*response)["reason"] = "timeout";
            return true;
        }
        return false;
    });
}
