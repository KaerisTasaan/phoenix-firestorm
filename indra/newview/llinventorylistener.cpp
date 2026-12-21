/**
 * @file llinventorylistener.cpp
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

#include "llviewerprecompiledheaders.h"

#include "llinventorylistener.h"

#include "llfloatersidepanelcontainer.h"
#include "llappearancemgr.h"
#include "llinventorybridge.h"
#include "llinventoryfunctions.h"
#include "llinventoryobserver.h"
#include "llinventorypanel.h"
#include "llfloaterreg.h"
#include "llfloater.h"
#include "llpanelmaininventory.h"
#include "llsidepanelinventory.h"
#include "lltransutil.h"
#include "llwearableitemslist.h"
#include "stringize.h"
#include "llcallbacklist.h"

#include <memory>

LLInventoryListener::LLInventoryListener()
  : LLEventAPI("LLInventory",
               "API for interactions with viewer Inventory items")
{
    add("getItemsInfo",
        "Return information about items or folders defined in [\"item_ids\"]:\n"
        "reply will contain [\"items\"] and [\"categories\"] result set keys",
        &LLInventoryListener::getItemsInfo,
        llsd::map("item_ids", LLSD(), "reply", LLSD()));

    add("getFolderTypeNames",
        "Return the table of folder type names, contained in [\"names\"]\n",
        &LLInventoryListener::getFolderTypeNames,
        llsd::map("reply", LLSD()));

    add("getAssetTypeNames",
        "Return the table of asset type names, contained in [\"names\"]\n",
        &LLInventoryListener::getAssetTypeNames,
        llsd::map("reply", LLSD()));

    add("getBasicFolderID",
        "Return the UUID of the folder by specified folder type name, for example:\n"
        "\"Textures\", \"My outfits\", \"Sounds\" and other basic folders which have associated type",
        &LLInventoryListener::getBasicFolderID,
        llsd::map("ft_name", LLSD(), "reply", LLSD()));

    add("getDirectDescendants",
        "Return result set keys [\"categories\"] and [\"items\"] for the direct\n"
        "descendants of the [\"folder_id\"]",
        &LLInventoryListener::getDirectDescendants,
        llsd::map("folder_id", LLSD(), "reply", LLSD()));

    add("collectDescendantsIf",
        "Return result set keys [\"categories\"] and [\"items\"] for the descendants\n"
        "of the [\"folder_id\"], if it passes specified filters:\n"
        "[\"name\"] is a substring of object's name,\n"
        "[\"desc\"] is a substring of object's description,\n"
        "asset [\"type\"] corresponds to the string name of the object's asset type\n"
        "[\"limit\"] sets item count limit in result set (default unlimited)\n"
        "[\"filter_links\"]: EXCLUDE_LINKS - don't show links, ONLY_LINKS - only show links, INCLUDE_LINKS - show links too (default)",
        &LLInventoryListener::collectDescendantsIf,
        llsd::map("folder_id", LLSD(), "reply", LLSD()));

    add("getUIState",
        "Return the bounded state of the active inventory panel.",
        &LLInventoryListener::getUIState,
        llsd::map("reply", LLSD()));
    add("expandFolder",
        "Expand a folder in the active inventory panel.",
        &LLInventoryListener::expandFolder,
        llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("collapseFolder",
        "Collapse a folder in the active inventory panel.",
        &LLInventoryListener::collapseFolder,
        llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("setFilter",
        "Set the filter text in the active inventory panel.",
        &LLInventoryListener::setFilter,
        llsd::map("filter", LLSD(), "reply", LLSD()));
    add("setSort",
        "Set sort values in the active inventory panel.",
        &LLInventoryListener::setSort,
        llsd::map("reply", LLSD()));
    add("setViewMode",
        "Set the active inventory panel view mode.",
        &LLInventoryListener::setViewMode,
        llsd::map("view_mode", LLSD(), "reply", LLSD()));
    add("enterSingleFolder",
        "Enter single-folder view on the default inventory panel.",
        &LLInventoryListener::enterSingleFolder,
        llsd::map("reply", LLSD()));
    add("leaveSingleFolder",
        "Leave single-folder view on the default inventory panel.",
        &LLInventoryListener::leaveSingleFolder,
        llsd::map("reply", LLSD()));
    add("selectObjects",
        "Replace the selection in the owning inventory surface.",
        &LLInventoryListener::selectObjects,
        llsd::map("object_ids", LLSD(), "reply", LLSD()));
    add("addToSelection",
        "Add objects to the selection in the owning inventory surface.",
        &LLInventoryListener::addToSelection,
        llsd::map("object_ids", LLSD(), "reply", LLSD()));
    add("removeFromSelection",
        "Remove objects from the selection in the owning inventory surface.",
        &LLInventoryListener::removeFromSelection,
        llsd::map("object_ids", LLSD(), "reply", LLSD()));
    add("getContextActions",
        "Return the live context menu of the owning inventory surface.",
        &LLInventoryListener::getContextActions,
        llsd::map("reply", LLSD()));
    add("invokeContextAction",
        "Run one live context action on the owning inventory surface.",
        &LLInventoryListener::invokeContextAction,
        llsd::map("action_id", LLSD(), "reply", LLSD()));
    add("continueAction",
        "Continue an inventory action that returned awaiting_input.",
        &LLInventoryListener::continueAction,
        llsd::map("continuation_id", LLSD(), "reply", LLSD()));
    add("renameObject",
        "Rename one inventory object and reply after the stored name matches.",
        &LLInventoryListener::renameObject,
        llsd::map("object_id", LLSD(), "name", LLSD(), "reply", LLSD()));
    add("createFolder",
        "Create a folder and reply with the new folder UUID.",
        &LLInventoryListener::createFolder,
        llsd::map("parent_id", LLSD(), "name", LLSD(), "reply", LLSD()));
    add("moveObjects",
        "Move the bound selection into the named folder.",
        &LLInventoryListener::moveObjects,
        llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("deleteSelection",
        "Delete the current selection of the owning inventory surface.",
        &LLInventoryListener::deleteSelection,
        llsd::map("reply", LLSD()));
    add("openPanel",
        "Open the inventory panel.",
        &LLInventoryListener::openPanel,
        llsd::map("reply", LLSD()));
    add("resolveLink",
        "Resolve an inventory link without changing viewer state.",
        &LLInventoryListener::resolveLink,
        llsd::map("object_id", LLSD(), "reply", LLSD()));
}

LLPanelMainInventory* active_inventory_main_panel()
{
    LLSidepanelInventory* sidepanel =
        LLFloaterSidePanelContainer::findPanel<LLSidepanelInventory>("inventory");
    return sidepanel ? sidepanel->getMainInventoryPanel() : nullptr;
}

void add_cat_info(LLEventAPI::Response& response, LLViewerInventoryCategory* cat)
{
    response["categories"].insert(cat->getUUID().asString(),
                                  llsd::map("id", cat->getUUID(),
                                            "name", cat->getName(),
                                            "parent_id", cat->getParentUUID(),
                                            "type", LLFolderType::lookup(cat->getPreferredType())));

};

void add_item_info(LLEventAPI::Response& response, LLViewerInventoryItem* item)
{
    response["items"].insert(item->getUUID().asString(),
                             llsd::map("id", item->getUUID(),
                                       "name", item->getName(),
                                       "parent_id", item->getParentUUID(),
                                       "desc", item->getDescription(),
                                       "inv_type", LLInventoryType::lookup(item->getInventoryType()),
                                       "asset_type", LLAssetType::lookup(item->getType()),
                                       "creation_date", LLSD::Integer(item->getCreationDate()),
                                       "asset_id", item->getAssetUUID(),
                                       "is_link", item->getIsLinkType(),
                                       "linked_id", item->getLinkedUUID()));
}

void add_objects_info(LLEventAPI::Response& response, LLInventoryModel::cat_array_t cat_array, LLInventoryModel::item_array_t item_array)
{
    for (auto& p : item_array)
    {
        add_item_info(response, p);
    }
    for (auto& p : cat_array)
    {
        add_cat_info(response, p);
    }
}

void LLInventoryListener::getItemsInfo(LLSD const &data)
{
    Response response(LLSD(), data);
    uuid_vec_t ids = LLSDParam<uuid_vec_t>(data["item_ids"]);
    for (auto &it : ids)
    {
        LLViewerInventoryItem* item = gInventory.getItem(it);
        if (item)
        {
            add_item_info(response, item);
        }
        else
        {
            LLViewerInventoryCategory *cat = gInventory.getCategory(it);
            if (cat)
            {
                add_cat_info(response, cat);
            }
        }
    }
}

void LLInventoryListener::getFolderTypeNames(LLSD const &data)
{
    Response response(llsd::map("names", LLFolderType::getTypeNames()), data);
}

void LLInventoryListener::getAssetTypeNames(LLSD const &data)
{
    Response response(llsd::map("names", LLAssetType::getTypeNames()), data);
}

void LLInventoryListener::getBasicFolderID(LLSD const &data)
{
    Response response(llsd::map("id", gInventory.findCategoryUUIDForType(LLFolderType::lookup(data["ft_name"].asString()))), data);
}


void LLInventoryListener::getDirectDescendants(LLSD const &data)
{
    Response response(LLSD(), data);
    LLUUID folder_id(data["folder_id"].asUUID());
    LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
    if (!cat)
    {
        return response.error(stringize("Folder ", std::quoted(data["folder_id"].asString()), " was not found"));
    }
    LLInventoryModel::cat_array_t* cats;
    LLInventoryModel::item_array_t* items;
    gInventory.getDirectDescendentsOf(folder_id, cats, items);

    add_objects_info(response, *cats, *items);
}

struct LLFilteredCollector : public LLInventoryCollectFunctor
{
    enum EFilterLink
    {
        INCLUDE_LINKS,  // show links too
        EXCLUDE_LINKS,  // don't show links
        ONLY_LINKS      // only show links
    };

    LLFilteredCollector(LLSD const &data);
    virtual ~LLFilteredCollector() {}
    virtual bool operator()(LLInventoryCategory *cat, LLInventoryItem *item) override;
    virtual bool exceedsLimit() override
    {
        // mItemLimit == 0 means unlimited
        return (mItemLimit && mItemLimit <= mItemCount);
    }

  protected:
    bool checkagainstType(LLInventoryCategory *cat, LLInventoryItem *item);
    bool checkagainstNameDesc(LLInventoryCategory *cat, LLInventoryItem *item);
    bool checkagainstLinks(LLInventoryCategory *cat, LLInventoryItem *item);

    LLAssetType::EType mType;
    std::string mName;
    std::string mDesc;
    EFilterLink mLinkFilter;

    S32 mItemLimit;
    S32 mItemCount;
};

void LLInventoryListener::collectDescendantsIf(LLSD const &data)
{
    Response response(LLSD(), data);
    LLUUID folder_id(data["folder_id"].asUUID());
    LLViewerInventoryCategory *cat = gInventory.getCategory(folder_id);
    if (!cat)
    {
        return response.error(stringize("Folder ", std::quoted(data["folder_id"].asString()), " was not found"));
    }
    LLInventoryModel::cat_array_t  cat_array;
    LLInventoryModel::item_array_t item_array;

    LLFilteredCollector collector = LLFilteredCollector(data);

    gInventory.collectDescendentsIf(folder_id, cat_array, item_array, LLInventoryModel::EXCLUDE_TRASH, collector);

    add_objects_info(response, cat_array, item_array);
}

namespace
{
const unsigned INVENTORY_PANEL_MAX_PAGE_SIZE = 100;
const unsigned INVENTORY_MAX_LINK_DEPTH = 8;

LLPanelMainInventory* require_inventory_panel(LLEventAPI::Response& response)
{
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !panel->isInventoryPanelAvailable())
    {
        response.setResponse(llsd::map("result", "rejected"));
        return nullptr;
    }
    return panel;
}

void reply_panel_state(LLEventAPI::Response& response, LLPanelMainInventory* panel)
{
    LLSD state = panel->getInventoryPanelState(INVENTORY_PANEL_MAX_PAGE_SIZE);
    if (!state.has("result"))
    {
        state["result"] = "completed";
    }
    response.setResponse(state);
}

class InventoryNameWait : public LLInventoryObserver
{
public:
    InventoryNameWait(const LLUUID& object_id, const std::string& name, std::shared_ptr<LLEventAPI::Response> response)
        : mObjectID(object_id), mName(name), mResponse(response)
    {
    }

    void changed(U32) override
    {
        LLInventoryObject* obj = gInventory.getObject(mObjectID);
        if (obj && obj->getName() == mName)
        {
            LLSD reply = mResponse->mResp;
            reply["result"] = "completed";
            reply["object_id"] = mObjectID;
            reply["name"] = mName;
            mResponse->setResponse(reply);
            gInventory.removeObserver(this);
            mResponse.reset();
            delete this;
        }
    }

private:
    LLUUID mObjectID;
    std::string mName;
    std::shared_ptr<LLEventAPI::Response> mResponse;
};

bool inventory_object_removed(const LLUUID& id);

class InventoryGoneWait : public LLInventoryObserver
{
public:
    InventoryGoneWait(const uuid_vec_t& object_ids, LLPanelMainInventory* panel, std::shared_ptr<LLEventAPI::Response> response)
        : mObjectIDs(object_ids), mPanel(panel), mResponse(response)
    {
    }

    void changed(U32) override
    {
        for (const LLUUID& id : mObjectIDs)
        {
            if (!inventory_object_removed(id))
            {
                return;
            }
        }
        LLSD reply = mPanel ? mPanel->getInventoryPanelState(INVENTORY_PANEL_MAX_PAGE_SIZE) : LLSD();
        reply["result"] = "completed";
        mResponse->setResponse(reply);
        gInventory.removeObserver(this);
        mResponse.reset();
        delete this;
    }

private:
    uuid_vec_t mObjectIDs;
    LLPanelMainInventory* mPanel;
    std::shared_ptr<LLEventAPI::Response> mResponse;
};

bool inventory_object_removed(const LLUUID& id)
{
    LLInventoryObject* obj = gInventory.getObject(id);
    if (!obj)
    {
        return true;
    }
    const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
    LLUUID parent = obj->getParentUUID();
    while (parent.notNull())
    {
        if (parent == trash_id)
        {
            return true;
        }
        LLInventoryObject* parent_obj = gInventory.getObject(parent);
        if (!parent_obj)
        {
            break;
        }
        parent = parent_obj->getParentUUID();
    }
    return false;
}

bool inventory_ids_gone(const uuid_vec_t& object_ids)
{
    for (const LLUUID& id : object_ids)
    {
        if (!inventory_object_removed(id))
        {
            return false;
        }
    }
    return true;
}

void wait_for_name(const LLUUID& object_id, const std::string& name, std::shared_ptr<LLEventAPI::Response> response)
{
    LLInventoryObject* obj = gInventory.getObject(object_id);
    if (obj && obj->getName() == name)
    {
        LLSD reply = response->mResp;
        reply["result"] = "completed";
        reply["object_id"] = object_id;
        reply["name"] = name;
        response->setResponse(reply);
        return;
    }
    InventoryNameWait* waiter = new InventoryNameWait(object_id, name, response);
    gInventory.addObserver(waiter);
}

LLSD action_args(const LLSD& data)
{
    if (data.has("arguments") && data["arguments"].isMap())
    {
        return data["arguments"];
    }
    return data;
}

void wait_for_filter(LLPanelMainInventory* panel, std::shared_ptr<LLEventAPI::Response> response)
{
    if (!panel || !panel->isInventoryPanelAvailable())
    {
        response->setResponse(llsd::map("result", "rejected"));
        return;
    }
    if (!panel->isInventoryPanelFilterSettled())
    {
        doOnIdleOneTime([panel, response]()
        {
            wait_for_filter(panel, response);
        });
        return;
    }
    LLSD reply = panel->getInventoryPanelState(INVENTORY_PANEL_MAX_PAGE_SIZE);
    reply["result"] = "completed";
    response->setResponse(reply);
}

void wait_for_gone(const uuid_vec_t& object_ids, LLPanelMainInventory* panel, std::shared_ptr<LLEventAPI::Response> response)
{
    if (inventory_ids_gone(object_ids))
    {
        LLSD reply = panel->getInventoryPanelState(INVENTORY_PANEL_MAX_PAGE_SIZE);
        reply["result"] = "completed";
        response->setResponse(reply);
        return;
    }
    InventoryGoneWait* waiter = new InventoryGoneWait(object_ids, panel, response);
    gInventory.addObserver(waiter);
}
}

void LLInventoryListener::getUIState(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel)
    {
        return;
    }

    unsigned max_rows = INVENTORY_PANEL_MAX_PAGE_SIZE;
    if (data["max_rows"].isInteger())
    {
        const S32 requested = data["max_rows"].asInteger();
        if (requested < 1)
        {
            response.setResponse(llsd::map("result", "rejected"));
            return;
        }
        max_rows = static_cast<unsigned>(requested);
    }
    LLSD state = panel->getInventoryPanelState(max_rows);
    if (!state.has("result"))
    {
        state["result"] = "completed";
    }
    response.setResponse(state);
}

void LLInventoryListener::expandFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel || !panel->setInventoryPanelExpansion(data["folder_id"].asUUID(), true))
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::collapseFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel || !panel->setInventoryPanelExpansion(data["folder_id"].asUUID(), false))
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::setFilter(LLSD const &data)
{
    auto response = std::make_shared<Response>(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(*response);
    if (!panel || !data["filter"].isString())
    {
        response->setResponse(llsd::map("result", "rejected"));
        return;
    }
    panel->setInventoryPanelFilter(data["filter"].asString());
    wait_for_filter(panel, response);
}

void LLInventoryListener::setSort(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel)
    {
        return;
    }
    panel->setInventoryPanelSort(data);
    reply_panel_state(response, panel);
}

void LLInventoryListener::setViewMode(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel || !data["view_mode"].isString() ||
        !panel->setInventoryPanelViewMode(data["view_mode"].asString()))
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::enterSingleFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    LLUUID folder_id;
    if (data.has("folder_id"))
    {
        folder_id = data["folder_id"].asUUID();
    }
    if (!panel || !panel->enterInventoryPanelSingleFolder(folder_id))
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::leaveSingleFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel || !panel->leaveInventoryPanelSingleFolder())
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::selectObjects(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    uuid_vec_t ids = LLSDParam<uuid_vec_t>(data["object_ids"]);
    if (!panel || !panel->setInventoryPanelSelection(ids))
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::addToSelection(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    uuid_vec_t ids = LLSDParam<uuid_vec_t>(data["object_ids"]);
    if (!panel || !panel->addInventoryPanelSelection(ids))
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::removeFromSelection(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    uuid_vec_t ids = LLSDParam<uuid_vec_t>(data["object_ids"]);
    if (!panel || !panel->removeInventoryPanelSelection(ids))
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::getContextActions(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel)
    {
        return;
    }
    response.setResponse(panel->getInventoryPanelContextActions());
}

void LLInventoryListener::invokeContextAction(LLSD const &data)
{
    auto response = std::make_shared<Response>(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(*response);
    if (!panel || !data["action_id"].isString())
    {
        response->setResponse(llsd::map("result", "rejected"));
        return;
    }
    const std::string action_id = data["action_id"].asString();
    const LLSD args = action_args(data);
    const std::string new_folder = "New Folder";
    if (action_id.size() >= new_folder.size() &&
        action_id.compare(action_id.size() - new_folder.size(), new_folder.size(), new_folder) == 0)
    {
        if (!args["name"].isString() || args["name"].asString().empty())
        {
            response->setResponse(llsd::map("result", "rejected"));
            return;
        }
        LLSD actions = panel->getInventoryPanelContextActions();
        bool found = false;
        for (LLSD::array_const_iterator it = actions["actions"].beginArray(); it != actions["actions"].endArray(); ++it)
        {
            if ((*it)["id"].asString() == action_id && (*it)["enabled"].asBoolean() && (*it)["visible"].asBoolean())
            {
                found = true;
                break;
            }
        }
        if (!found)
        {
            response->setResponse(llsd::map("result", "rejected"));
            return;
        }
        const LLUUID parent = panel->resolveInventoryPanelCreateParent(LLUUID::null);
        if (parent.isNull())
        {
            response->setResponse(llsd::map("result", "rejected"));
            return;
        }
        panel->createInventoryPanelFolder(parent, args["name"].asString(),
            [response](LLSD reply)
            {
                response->setResponse(reply);
            });
        return;
    }
    LLSD started = panel->invokeInventoryPanelAction(action_id, args);
    response->setResponse(started);
    const std::string result = started["result"].asString();
    if (result == "rejected" || result == "stale" || result == "unsupported" || result == "awaiting_input")
    {
        return;
    }
    if (action_id.find("Rename") != std::string::npos && args["name"].isString())
    {
        wait_for_name(started["object_id"].asUUID(), args["name"].asString(), response);
        return;
    }
    if (action_id.find("Delete") != std::string::npos)
    {
        uuid_vec_t bound;
        for (LLSD::array_const_iterator it = started["selected"].beginArray(); it != started["selected"].endArray(); ++it)
        {
            bound.push_back(it->asUUID());
        }
        wait_for_gone(bound, panel, response);
    }
}

void LLInventoryListener::continueAction(LLSD const &data)
{
    auto response = std::make_shared<Response>(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(*response);
    if (!panel)
    {
        return;
    }
    const LLSD args = action_args(data);
    LLSD started = panel->continueInventoryPanelAction(data["continuation_id"].asUUID(), args);
    response->setResponse(started);
    const std::string result = started["result"].asString();
    if (result == "rejected" || result == "stale" || result == "unsupported" || result == "awaiting_input")
    {
        return;
    }
    if (args["name"].isString() && started.has("object_id"))
    {
        wait_for_name(started["object_id"].asUUID(), args["name"].asString(), response);
        return;
    }
    if (started.has("bound_ids"))
    {
        uuid_vec_t bound;
        for (LLSD::array_const_iterator it = started["bound_ids"].beginArray(); it != started["bound_ids"].endArray(); ++it)
        {
            bound.push_back(it->asUUID());
        }
        wait_for_gone(bound, panel, response);
    }
}

void LLInventoryListener::renameObject(LLSD const &data)
{
    auto response = std::make_shared<Response>(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(*response);
    if (!panel || !data["name"].isString())
    {
        response->setResponse(llsd::map("result", "rejected"));
        return;
    }
    const LLUUID object_id = data["object_id"].asUUID();
    const std::string name = data["name"].asString();
    LLSD started = panel->renameInventoryPanelObject(object_id, name);
    if (started["result"].asString() == "rejected")
    {
        response->setResponse(started);
        return;
    }
    response->setResponse(started);
    wait_for_name(object_id, name, response);
}

void LLInventoryListener::createFolder(LLSD const &data)
{
    auto response = std::make_shared<Response>(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(*response);
    if (!panel || !data["name"].isString())
    {
        response->setResponse(llsd::map("result", "rejected"));
        return;
    }
    const LLUUID parent = panel->resolveInventoryPanelCreateParent(data["parent_id"].asUUID());
    if (parent.isNull())
    {
        response->setResponse(llsd::map("result", "rejected"));
        return;
    }
    panel->createInventoryPanelFolder(parent, data["name"].asString(),
        [response](LLSD reply)
        {
            response->setResponse(reply);
        });
}

void LLInventoryListener::moveObjects(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(response);
    if (!panel)
    {
        return;
    }
    response.setResponse(panel->moveInventoryPanelSelection(data["folder_id"].asUUID()));
}

void LLInventoryListener::deleteSelection(LLSD const &data)
{
    auto response = std::make_shared<Response>(LLSD(), data);
    LLPanelMainInventory* panel = require_inventory_panel(*response);
    if (!panel)
    {
        return;
    }
    uuid_vec_t bound;
    LLSD state = panel->getInventoryPanelState(INVENTORY_PANEL_MAX_PAGE_SIZE);
    for (LLSD::array_const_iterator it = state["selected"].beginArray(); it != state["selected"].endArray(); ++it)
    {
        bound.push_back(it->asUUID());
    }
    LLSD started = panel->deleteInventoryPanelSelection();
    response->setResponse(started);
    if (started["result"].asString() == "completed")
    {
        wait_for_gone(bound, panel, response);
    }
}

void LLInventoryListener::openPanel(LLSD const &data)
{
    Response response(LLSD(), data);
    LLFloater* floater = LLFloaterReg::showInstance("inventory");
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!floater || !panel)
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }
    reply_panel_state(response, panel);
}

void LLInventoryListener::resolveLink(LLSD const &data)
{
    Response response(LLSD(), data);
    LLUUID current_id(data["object_id"].asUUID());
    if (current_id.isNull())
    {
        response.setResponse(llsd::map("result", "rejected"));
        return;
    }

    LLSD chain = LLSD::emptyArray();
    for (unsigned depth = 0; depth <= INVENTORY_MAX_LINK_DEPTH; ++depth)
    {
        LLViewerInventoryItem* item = gInventory.getItem(current_id);
        if (!item)
        {
            response["result"] = "completed";
            response["status"] = "not_found";
            response["chain"] = chain;
            return;
        }
        chain.append(item->getUUID());
        if (!item->getIsLinkType())
        {
            response["result"] = "completed";
            response["status"] = "resolved";
            response["target_id"] = item->getUUID();
            response["chain"] = chain;
            return;
        }
        if (depth == INVENTORY_MAX_LINK_DEPTH)
        {
            response["result"] = "completed";
            response["status"] = "link_depth_exceeded";
            response["chain"] = chain;
            return;
        }
        current_id = item->getLinkedUUID();
        if (current_id.isNull())
        {
            response["result"] = "completed";
            response["status"] = "broken_link";
            response["chain"] = chain;
            return;
        }
    }
}

LLFilteredCollector::LLFilteredCollector(LLSD const &data) :
    mType(LLAssetType::EType::AT_UNKNOWN),
    mLinkFilter(INCLUDE_LINKS),
    mItemLimit(0),
    mItemCount(0)
{

    mName = data["name"].asString();
    mDesc = data["desc"].asString();

    if (data.has("type"))
    {
        mType = LLAssetType::lookup(data["type"]);
    }
    if (data.has("filter_links"))
    {
        if (data["filter_links"] == "EXCLUDE_LINKS")
        {
            mLinkFilter = EXCLUDE_LINKS;
        }
        else if (data["filter_links"] == "ONLY_LINKS")
        {
            mLinkFilter = ONLY_LINKS;
        }
    }
    if (data["limit"].isInteger())
    {
        mItemLimit = std::max(data["limit"].asInteger(), 1);
    }
}

bool LLFilteredCollector::operator()(LLInventoryCategory *cat, LLInventoryItem *item)
{
    bool passed = checkagainstType(cat, item);
    passed = passed && checkagainstNameDesc(cat, item);
    passed = passed && checkagainstLinks(cat, item);

    if (passed)
    {
        ++mItemCount;
    }
    return passed;
}

bool LLFilteredCollector::checkagainstNameDesc(LLInventoryCategory *cat, LLInventoryItem *item)
{
    std::string name, desc;
    bool passed(true);
    if (cat)
    {
        if (!mDesc.empty()) return false;
        name = cat->getName();
    }
    if (item)
    {
        name = item->getName();
        passed = (mDesc.empty() || (item->getDescription().find(mDesc) != std::string::npos));
    }

    return passed && (mName.empty() || name.find(mName) != std::string::npos);
}

bool LLFilteredCollector::checkagainstType(LLInventoryCategory *cat, LLInventoryItem *item)
{
    if (mType == LLAssetType::AT_UNKNOWN)
    {
        return true;
    }
    if (cat && (mType == LLAssetType::AT_CATEGORY))
    {
        return true;
    }
    if (item && item->getType() == mType)
    {
        return true;
    }
    return false;
}

bool LLFilteredCollector::checkagainstLinks(LLInventoryCategory *cat, LLInventoryItem *item)
{
    bool is_link = cat ? cat->getIsLinkType() : item->getIsLinkType();
    if (is_link && (mLinkFilter == EXCLUDE_LINKS))
        return false;
    if (!is_link && (mLinkFilter == ONLY_LINKS))
        return false;
    return true;
}
