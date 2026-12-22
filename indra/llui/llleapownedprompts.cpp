/**
 * @file llleapownedprompts.cpp
 * @brief Prompt ownership shared by inventory, quit, and notification replies.
 */

#include "linden_common.h"
#include "llleapownedprompts.h"

#include <map>

namespace
{
    std::map<LLUUID, std::string> sOwned;
    std::string sExpected;
}

void leapClaimPrompt(const LLUUID& notification_id, const std::string& owner)
{
    if (notification_id.notNull())
    {
        sOwned[notification_id] = owner;
    }
}

void leapReleasePrompt(const LLUUID& notification_id)
{
    sOwned.erase(notification_id);
}

std::string leapPromptOwner(const LLUUID& notification_id)
{
    auto it = sOwned.find(notification_id);
    return it == sOwned.end() ? std::string() : it->second;
}

void leapExpectPrompt(const std::string& owner)
{
    sExpected = owner;
}

void leapClearExpect()
{
    sExpected.clear();
}

std::string leapExpectedOwner()
{
    return sExpected;
}
