/**
 * @file llleapownedprompts.h
 * @brief Prompt ownership shared by inventory, quit, and notification replies.
 */

#ifndef LL_LLLEAPOWNEDPROMPTS_H
#define LL_LLLEAPOWNEDPROMPTS_H

#include "lluuid.h"
#include <string>

void leapClaimPrompt(const LLUUID& notification_id, const std::string& owner);
void leapReleasePrompt(const LLUUID& notification_id);
std::string leapPromptOwner(const LLUUID& notification_id);
void leapExpectPrompt(const std::string& owner);
void leapClearExpect();
std::string leapExpectedOwner();

#endif
