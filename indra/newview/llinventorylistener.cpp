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
#include "llinventorymcpcontract.h"
#include "llinventorypanel.h"
#include "llpanelmaininventory.h"
#include "llsidepanelinventory.h"
#include "lltransutil.h"
#include "llwearableitemslist.h"
#include "stringize.h"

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
        llsd::map("max_rows", LLSD(), "reply", LLSD()));
    add("expandFolder",
        "Expand a folder in the active inventory panel.",
        &LLInventoryListener::expandFolder,
        llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("collapseFolder",
        "Collapse a folder in the active inventory panel.",
        &LLInventoryListener::collapseFolder,
        llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("selectObject",
        "Select an object in the active inventory panel.",
        &LLInventoryListener::selectObject,
        llsd::map("object_id", LLSD(), "reply", LLSD()));
    add("setFilter",
        "Set the filter text in the active inventory panel.",
        &LLInventoryListener::setFilter,
        llsd::map("filter", LLSD(), "reply", LLSD()));
    add("setSort",
        "Set the sort order in the active inventory panel.",
        &LLInventoryListener::setSort,
        llsd::map("sort_order", LLSD(), "reply", LLSD()));
    add("setViewMode",
        "Set the active inventory panel view mode.",
        &LLInventoryListener::setViewMode,
        llsd::map("view_mode", LLSD(), "reply", LLSD()));
    add("getContextActions",
        "Return available context actions for an inventory object.",
        &LLInventoryListener::getContextActions,
        llsd::map("object_id", LLSD(), "reply", LLSD()));
    add("resolveLink",
        "Resolve an inventory link without changing viewer state.",
        &LLInventoryListener::resolveLink,
        llsd::map("object_id", LLSD(), "reply", LLSD()));
    add("renameObject",
        "Rename an inventory object through the active inventory panel.",
        &LLInventoryListener::renameObject,
        llsd::map("object_id", LLSD(), "name", LLSD(), "reply", LLSD()));
    add("createFolder",
        "Create a child folder through the active inventory panel.",
        &LLInventoryListener::createFolder,
        llsd::map("parent_id", LLSD(), "name", LLSD(), "reply", LLSD()));
    add("moveObject",
        "Move an inventory object into a folder through the active inventory panel.",
        &LLInventoryListener::moveObject,
        llsd::map("object_id", LLSD(), "folder_id", LLSD(), "reply", LLSD()));
    add("deleteObject",
        "Move an empty inventory folder to Trash through the active inventory panel.",
        &LLInventoryListener::deleteObject,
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

void LLInventoryListener::getUIState(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel)
    {
        return response.error("The inventory panel is unavailable");
    }

    unsigned max_rows = LLInventoryMCP::MAX_PAGE_SIZE;
    if (data["max_rows"].isInteger())
    {
        const S32 requested = data["max_rows"].asInteger();
        if (requested < 1)
        {
            return response.error("max_rows must be greater than zero");
        }
        max_rows = static_cast<unsigned>(requested);
    }
    response.setResponse(panel->getInventoryMCPState(max_rows));
}

void LLInventoryListener::expandFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !panel->setInventoryMCPExpansion(data["folder_id"].asUUID(), true))
    {
        return response.error("The folder is unavailable in the active inventory panel");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::collapseFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !panel->setInventoryMCPExpansion(data["folder_id"].asUUID(), false))
    {
        return response.error("The folder is unavailable in the active inventory panel");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::selectObject(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !panel->setInventoryMCPSelection(data["object_id"].asUUID()))
    {
        return response.error("The object is unavailable in the active inventory panel");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::setFilter(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !data["filter"].isString())
    {
        return response.error("The inventory panel or filter is unavailable");
    }
    panel->setInventoryMCPFilter(data["filter"].asString());
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::setSort(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !data["sort_order"].isInteger())
    {
        return response.error("The inventory panel or sort order is unavailable");
    }
    panel->setInventoryMCPSort(static_cast<U32>(data["sort_order"].asInteger()));
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::setViewMode(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !data["view_mode"].isString() ||
        !panel->setInventoryMCPViewMode(data["view_mode"].asString()))
    {
        return response.error("The inventory panel or view mode is unavailable");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::getContextActions(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel)
    {
        return response.error("The inventory panel is unavailable");
    }

    LLInventoryPanel* active_panel = panel->getActivePanel();
    LLFolderViewItem* item = active_panel ? active_panel->getItemByID(data["object_id"].asUUID()) : nullptr;
    auto* bridge = item
        ? dynamic_cast<LLInvFVBridge*>(item->getViewModelItem())
        : nullptr;
    if (!bridge)
    {
        return response.error("The object is unavailable in the active inventory panel");
    }

    LLSD actions = LLSD::emptyArray();
    auto add_action = [&actions](const char* id, const char* label, bool available)
    {
        actions.append(llsd::map("id", id, "label", label, "available", available));
    };
    add_action("open", "Open", true);
    add_action("rename", "Rename", bridge->isItemRenameable());
    add_action("move", "Move", bridge->isItemMovable());
    add_action("copy", "Copy", bridge->isItemCopyable());
    add_action("delete", "Delete", bridge->isItemRemovable());

    response["actions"] = actions;
    response["object_id"] = bridge->getUUID();
}

void LLInventoryListener::renameObject(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !data["name"].isString() ||
        !panel->renameInventoryMCPObject(data["object_id"].asUUID(), data["name"].asString()))
    {
        return response.error("The object cannot be renamed in the active inventory panel");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::createFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !data["name"].isString() ||
        !panel->createInventoryMCPFolder(data["parent_id"].asUUID(), data["name"].asString()))
    {
        return response.error("The folder cannot be created in the active inventory panel");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::moveObject(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel ||
        !panel->moveInventoryMCPObject(data["object_id"].asUUID(), data["folder_id"].asUUID()))
    {
        return response.error("The object cannot be moved in the active inventory panel");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::deleteObject(LLSD const &data)
{
    Response response(LLSD(), data);
    LLPanelMainInventory* panel = active_inventory_main_panel();
    if (!panel || !panel->deleteInventoryMCPObject(data["object_id"].asUUID()))
    {
        return response.error("The object cannot be deleted in the active inventory panel");
    }
    response.setResponse(panel->getInventoryMCPState(LLInventoryMCP::MAX_PAGE_SIZE));
}

void LLInventoryListener::resolveLink(LLSD const &data)
{
    Response response(LLSD(), data);
    LLUUID current_id(data["object_id"].asUUID());
    if (current_id.isNull())
    {
        return response.error("object_id must be a valid UUID");
    }

    LLSD chain = LLSD::emptyArray();
    for (unsigned depth = 0; depth <= LLInventoryMCP::MAX_LINK_DEPTH; ++depth)
    {
        LLViewerInventoryItem* item = gInventory.getItem(current_id);
        if (!item)
        {
            response["status"] = "not_found";
            response["chain"] = chain;
            return;
        }
        chain.append(item->getUUID());
        if (!item->getIsLinkType())
        {
            response["status"] = "resolved";
            response["target_id"] = item->getUUID();
            response["chain"] = chain;
            return;
        }
        if (depth == LLInventoryMCP::MAX_LINK_DEPTH)
        {
            response["status"] = "link_depth_exceeded";
            response["chain"] = chain;
            return;
        }
        current_id = item->getLinkedUUID();
        if (current_id.isNull())
        {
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
