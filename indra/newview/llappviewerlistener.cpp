/**
 * @file   llappviewerlistener.cpp
 * @author Nat Goodspeed
 * @date   2009-06-23
 * @brief  Implementation for llappviewerlistener.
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
#include "llappviewerlistener.h"
// STL headers
#include <map>
// std headers
// external library headers
// other Linden headers
#include "llappviewer.h"
#include "llleapownedprompts.h"
#include "llnotificationptr.h"
#include "llnotifications.h"
#include "lluuid.h"

namespace
{
    struct QuitContinuation
    {
        LLUUID continuation_id;
        LLUUID notification_id;
    };

    QuitContinuation sQuit;

    LLNotificationPtr find_confirm_quit()
    {
        LLNotificationChannelPtr channel(LLNotifications::instance().getChannel("Visible"));
        if (!channel)
        {
            return nullptr;
        }
        LLNotificationPtr found;
        channel->forEachNotification([&found](LLNotificationPtr note)
        {
            if (note && note->getName() == "ConfirmQuit")
            {
                found = note;
            }
        });
        return found;
    }

    LLSD notification_response_from_arguments(const LLSD& arguments, LLNotificationPtr note)
    {
        if (arguments.has("response") && arguments["response"].isMap())
        {
            return arguments["response"];
        }

        LLSD response = LLSD::emptyMap();
        std::string button = arguments["button"].asString();
        if (button.empty() && arguments.has("accept"))
        {
            button = arguments["accept"].asBoolean() ? "OK_okcancelignore" : "Cancel_okcancelignore";
        }
        if (button.empty() && arguments.has("option"))
        {
            const S32 option = arguments["option"].asInteger();
        if (note && note->getForm())
        {
            const LLSD form = note->getForm()->asLLSD();
            if (option >= 0 && option < form.size())
            {
                button = form[option]["name"].asString();
            }
        }
        }
        if (button.empty())
        {
            button = "OK_okcancelignore";
        }
        response[button] = true;
        return response;
    }
}

LLAppViewerListener::LLAppViewerListener(const LLAppViewerGetter& getter):
    LLEventAPI("LLAppViewer",
               "LLAppViewer listener to (e.g.) request shutdown"),
    mAppViewerGetter(getter)
{
    // add() every method we want to be able to invoke via this event API.
    add("requestQuit",
        "Ask to quit nicely",
        &LLAppViewerListener::requestQuit);
    add("forceQuit",
        "Quit abruptly",
        &LLAppViewerListener::forceQuit);
    add("userQuit",
        "Run File Quit and reply with the observed quit state.",
        &LLAppViewerListener::userQuit,
        llsd::map("reply", LLSD()));
    add("continueQuit",
        "Answer the bound ConfirmQuit. Requires continuation_id. Optional arguments hold the prompt answer.",
        &LLAppViewerListener::continueQuit,
        llsd::map("continuation_id", LLSD(), "reply", LLSD()));
}

void LLAppViewerListener::requestQuit(const LLSD& event)
{
    LL_INFOS() << "Listener requested quit" << LL_ENDL;
    mAppViewerGetter()->requestQuit();
}

void LLAppViewerListener::forceQuit(const LLSD& event)
{
    LL_INFOS() << "Listener requested force quit" << LL_ENDL;
    mAppViewerGetter()->forceQuit();
}

void LLAppViewerListener::userQuit(const LLSD& event)
{
    Response response(LLSD(), event);
    LLAppViewer* app = mAppViewerGetter();
    if (!app)
    {
        response["result"] = "rejected";
        response["reason"] = "viewer is unavailable";
        return;
    }

    leapExpectPrompt("quit");
    app->userQuit();
    LLNotificationPtr prompt = find_confirm_quit();
    if (prompt)
    {
        sQuit.continuation_id.generate();
        sQuit.notification_id = prompt->id();
        leapClaimPrompt(prompt->id(), "quit");
        response["result"] = "awaiting_input";
        response["continuation_id"] = sQuit.continuation_id;
        response["notification_uuid"] = prompt->id();
        response["notification_name"] = prompt->getName();
        response["message"] = prompt->getMessage();
        leapClearExpect();
        return;
    }

    leapClearExpect();
    response["result"] = "completed";
    response["reason"] = "quit requested";
}

void LLAppViewerListener::continueQuit(const LLSD& event)
{
    Response response(LLSD(), event);
    if (!event.has("continuation_id"))
    {
        response["result"] = "stale";
        response["reason"] = "continuation_id is missing";
        return;
    }

    const LLUUID continuation_id(event["continuation_id"].asUUID());
    if (sQuit.continuation_id.isNull() || continuation_id != sQuit.continuation_id)
    {
        response["result"] = "stale";
        response["reason"] = "continuation does not match";
        return;
    }

    LLNotificationPtr prompt = find_confirm_quit();
    if (!prompt || prompt->id() != sQuit.notification_id)
    {
        leapReleasePrompt(sQuit.notification_id);
        sQuit = QuitContinuation();
        response["result"] = "stale";
        response["reason"] = "ConfirmQuit is not the bound prompt";
        return;
    }

    const LLSD arguments = event.has("arguments") ? event["arguments"] : LLSD();
    if (arguments.has("option"))
    {
        const S32 option = arguments["option"].asInteger();
        bool valid_option = false;
        if (prompt->getForm())
        {
            const LLSD form = prompt->getForm()->asLLSD();
            valid_option = option >= 0 && option < form.size();
        }
        if (!valid_option)
        {
            response["result"] = "rejected";
            response["reason"] = "option is out of range";
            return;
        }
    }
    const LLSD answer = notification_response_from_arguments(arguments, prompt);
    bool selected = false;
    if (prompt->getForm())
    {
        const LLSD form = prompt->getForm()->asLLSD();
        for (S32 i = 0; i < form.size(); ++i)
        {
            const LLSD& element = form[i];
            if (element.has("name") && answer.has(element["name"].asString()) && answer[element["name"].asString()].asBoolean())
            {
                selected = true;
                break;
            }
        }
    }
    if (!selected)
    {
        response["result"] = "rejected";
        response["reason"] = "answer does not select a prompt button";
        return;
    }
    prompt->respond(answer);
    leapReleasePrompt(prompt->id());
    sQuit = QuitContinuation();
    response["result"] = "completed";
    response["reason"] = "quit requested";
}
