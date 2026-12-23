/**
 * @file llinventorylistener.h
 *
 * $LicenseInfo:firstyear=2024&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2024, Linden Research, Inc.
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


#ifndef LL_LLINVENTORYLISTENER_H
#define LL_LLINVENTORYLISTENER_H

#include "lleventapi.h"

class LLInventoryListener : public LLEventAPI
{
public:
    LLInventoryListener();

private:
    void getItemsInfo(LLSD const &data);
    void getFolderTypeNames(LLSD const &data);
    void getAssetTypeNames(LLSD const &data);
    void getBasicFolderID(LLSD const &data);
    void getDirectDescendants(LLSD const &data);
    void collectDescendantsIf(LLSD const &data);

    void openPanel(LLSD const &data);
    void getUIState(LLSD const &data);
    void getRoot(LLSD const &data);
    void getUserItemsInfo(LLSD const &data);
    void getUserDirectDescendants(LLSD const &data);
    void expandFolder(LLSD const &data);
    void collapseFolder(LLSD const &data);
    void setFilter(LLSD const &data);
    void setTab(LLSD const &data);
    void getLoadState(LLSD const &data);
    void setSort(LLSD const &data);
    void selectObjects(LLSD const &data);
    void addToSelection(LLSD const &data);
    void removeFromSelection(LLSD const &data);
    void openMenu(LLSD const &data);
    void getContextActions(LLSD const &data);
    void invokeContextAction(LLSD const &data);
    void closeMenu(LLSD const &data);
    void continueAction(LLSD const &data);
    void renameObject(LLSD const &data);
    void createFolder(LLSD const &data);
    void deleteSelection(LLSD const &data);
    void copySelection(LLSD const &data);
    void cutSelection(LLSD const &data);
    void pasteInto(LLSD const &data);
    void pasteLinkInto(LLSD const &data);
    void protectFolder(LLSD const &data);
    void unprotectFolder(LLSD const &data);
    void getPermissions(LLSD const &data);
    void resolveLink(LLSD const &data);
    void getLinkReplaceState(LLSD const &data);
    void setLinkReplaceSource(LLSD const &data);
    void setLinkReplaceTarget(LLSD const &data);
    void setLinkReplaceDeleteOnly(LLSD const &data);
    void refreshLinkReplace(LLSD const &data);
    void startLinkReplace(LLSD const &data);
    void stopLinkReplace(LLSD const &data);
};

#endif // LL_LLINVENTORYLISTENER_H
