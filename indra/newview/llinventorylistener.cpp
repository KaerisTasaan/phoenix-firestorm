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

#include "llagent.h"
#include "llbutton.h"
#include "llcallbacklist.h"
#include "llclipboard.h"
#include "lldbstrings.h"
#include "llfiltereditor.h"
#include "llfloaterlinkreplace.h"
#include "llfloaterreg.h"
#include "llfloatersidepanelcontainer.h"
#include "llinventoryfilter.h"
#include "llfolderview.h"
#include "llfolderviewitem.h"
#include "llfolderviewmodelinventory.h"
#include "llinventorybridge.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llinventorypanel.h"
#include "llleapdisconnect.h"
#include "llleapownedprompts.h"
#include "lllineeditor.h"
#include "llmath.h"
#include "llmenubutton.h"
#include "llmenugl.h"
#include "llnotifications.h"
#include "llpanelmaininventory.h"
#include "llpermissions.h"
#include "llsidepanelinventory.h"
#include "llstartup.h"
#include "llviewercontrol.h"
#include "lltabcontainer.h"
#include "lltextbox.h"
#include "lltimer.h"
#include "lltransutil.h"
#include "llviewermenu.h"
#include "llviewerinventory.h"
#include "stringize.h"

#include <cerrno>
#include <climits>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace
{
    const U32 MAX_UI_STATE_ROWS = 100;
    const U32 MAX_DESCENDANT_PAGE = 100;
    const U32 MAX_LINK_DEPTH = 8;
    const F64 UI_WAIT_SECONDS = 5.0;
    const F64 NAME_WAIT_SECONDS = 15.0;
    const char* PASTE_PARTIAL_MESSAGE = "Paste complete but may be partial, inspect results to check outcome.";
    const char* INCOMPLETE_LIST_MESSAGE = "List may be incomplete, inspect load state.";

    using ResponsePtr = std::shared_ptr<LLEventAPI::Response>;

    struct MenuBind
    {
        LLUUID token;
        std::string kind;
        std::string tab;
        uuid_vec_t selection;
        LLHandle<LLView> menu;
    };

    struct Continuation
    {
        LLUUID continuation_id;
        LLUUID notification_id;
        std::string stage;
        uuid_vec_t object_ids;
        LLUUID folder_id;
        LLSD arguments;
        std::string tab;
        S32 clipboard_generation = 0;
        bool clipboard_cut = false;
        bool bind_clipboard = false;
        std::set<LLUUID> before_children;
        LLHandle<LLFloater> floater;
        LLUUID source_id;
        LLUUID target_id;
        bool delete_only = false;
        U32 input_revision = 0;
    };

    struct UiRowView
    {
        LLUUID token;
        std::string fingerprint;
        std::vector<LLSD> rows;
    };

    MenuBind sMenu;
    Continuation sContinuation;
    UiRowView sUiRowView;
    std::string sUiCursor;

    void set_result(LLEventAPI::Response& response, const char* result, const std::string& reason = std::string())
    {
        response["result"] = result;
        if (!reason.empty())
        {
            response["reason"] = reason;
        }
    }

    bool parse_cursor_offset(const std::string& text, U32& offset)
    {
        if (text.empty())
        {
            return false;
        }
        for (char c : text)
        {
            if (c < '0' || c > '9')
            {
                return false;
            }
        }
        errno = 0;
        char* end = nullptr;
        const unsigned long value = std::strtoul(text.c_str(), &end, 10);
        if (errno == ERANGE || end != text.c_str() + text.size() || value > UINT_MAX)
        {
            return false;
        }
        offset = static_cast<U32>(value);
        return true;
    }

    bool renamer_visible(LLFolderView* root);
    bool is_created_folder(const LLUUID& created, const LLUUID& dest, const std::set<LLUUID>& before_children);
    void close_open_menu();

    LLUUID view_uuid(LLFolderViewItem* item)
    {
        if (!item || !item->getViewModelItem())
        {
            return LLUUID::null;
        }
        LLFolderViewModelItemInventory* model =
            dynamic_cast<LLFolderViewModelItemInventory*>(item->getViewModelItem());
        if (!model)
        {
            return LLUUID::null;
        }
        if (model->getUUID().notNull())
        {
            return model->getUUID();
        }
        LLInventoryObject* object = model->getInventoryObject();
        return object ? object->getUUID() : LLUUID::null;
    }

    bool in_user_inventory(const LLUUID& id)
    {
        if (id.isNull())
        {
            return false;
        }
        const LLUUID& root = gInventory.getRootFolderID();
        if (id == root)
        {
            return true;
        }
        return gInventory.isObjectDescendentOf(id, root);
    }

    bool is_library_id(const LLUUID& id)
    {
        if (id.isNull())
        {
            return false;
        }
        const LLUUID& library = gInventory.getLibraryRootFolderID();
        return id == library || gInventory.isObjectDescendentOf(id, library);
    }

    LLPanelMainInventory* find_main_panel()
    {
        LLSidepanelInventory* sidepanel =
            LLFloaterSidePanelContainer::findPanel<LLSidepanelInventory>("inventory");
        return sidepanel ? sidepanel->getMainInventoryPanel() : nullptr;
    }

    LLTabContainer* filter_tabs(LLPanelMainInventory* panel)
    {
        return panel ? panel->getChild<LLTabContainer>("inventory filter tabs") : nullptr;
    }

    std::set<LLUUID> folder_child_ids(const LLUUID& folder_id);

    std::string active_tab_name(LLPanelMainInventory* panel)
    {
        LLTabContainer* tabs = filter_tabs(panel);
        LLPanel* current = tabs ? tabs->getCurrentPanel() : nullptr;
        return current ? current->getName() : std::string();
    }

    uuid_vec_t selected_ids(LLInventoryPanel* panel)
    {
        uuid_vec_t ids;
        LLFolderView* root = panel ? panel->getRootFolder() : nullptr;
        if (!root)
        {
            return ids;
        }
        for (LLFolderViewItem* item : root->getSelectedItems())
        {
            const LLUUID id = view_uuid(item);
            if (id.notNull())
            {
                ids.push_back(id);
            }
        }
        return ids;
    }

    LLSD ids_as_llsd(const uuid_vec_t& ids)
    {
        LLSD out = LLSD::emptyArray();
        for (const LLUUID& id : ids)
        {
            out.append(id);
        }
        return out;
    }

    LLSD clipboard_state()
    {
        LLSD state;
        std::vector<LLUUID> objects;
        LLClipboard::instance().pasteFromClipboard(objects);
        state["object_ids"] = ids_as_llsd(objects);
        state["cut"] = LLClipboard::instance().isCutMode();
        state["generation"] = LLClipboard::instance().getGeneration();
        return state;
    }

    std::set<LLUUID> visible_notification_ids()
    {
        std::set<LLUUID> ids;
        LLNotificationChannelPtr channel(LLNotifications::instance().getChannel("Visible"));
        if (!channel)
        {
            return ids;
        }
        channel->forEachNotification([&ids](LLNotificationPtr note)
        {
            if (note)
            {
                ids.insert(note->id());
            }
        });
        return ids;
    }

    LLNotificationPtr first_new_notification(const std::set<LLUUID>& before)
    {
        LLNotificationPtr found;
        LLNotificationChannelPtr channel(LLNotifications::instance().getChannel("Visible"));
        if (!channel)
        {
            return found;
        }
        channel->forEachNotification([&](LLNotificationPtr note)
        {
            if (note && !before.count(note->id()) && !found)
            {
                found = note;
            }
        });
        return found;
    }

    LLSD notification_snapshot(LLNotificationPtr note)
    {
        LLSD info;
        if (!note)
        {
            return info;
        }
        info["uuid"] = note->id();
        info["name"] = note->getName();
        info["message"] = note->getMessage();
        if (note->getForm())
        {
            info["form"] = note->getForm()->asLLSD();
        }
        return info;
    }

    LLSD visible_notifications()
    {
        LLSD list = LLSD::emptyArray();
        LLNotificationChannelPtr channel(LLNotifications::instance().getChannel("Visible"));
        if (!channel)
        {
            return list;
        }
        channel->forEachNotification([&list](LLNotificationPtr note)
        {
            if (note)
            {
                list.append(notification_snapshot(note));
            }
        });
        return list;
    }

    LLSD notification_response_from_arguments(const LLSD& arguments, LLNotificationPtr note)
    {
        if (arguments.has("response") && arguments["response"].isMap())
        {
            return arguments["response"];
        }
        LLSD response = LLSD::emptyMap();
        std::string button = arguments["button"].asString();
        if (button.empty() && arguments.has("accept") && note && note->getForm())
        {
            const bool accept = arguments["accept"].asBoolean();
            const LLSD form = note->getForm()->asLLSD();
            const S32 count = form.size();
            for (S32 i = 0; i < count; ++i)
            {
                const LLSD& element = form[i];
                if (element.has("name"))
                {
                    const std::string name = element["name"].asString();
                    if (accept && (element["default"].asBoolean() || i == 0))
                    {
                        button = name;
                        break;
                    }
                    if (!accept && i == count - 1)
                    {
                        button = name;
                    }
                }
            }
        }
        if (button.empty() && arguments.has("option") && note && note->getForm())
        {
            const LLSD form = note->getForm()->asLLSD();
            const S32 option = arguments["option"].asInteger();
            if (option >= 0 && option < form.size())
            {
                button = form[option]["name"].asString();
            }
        }
        if (button.empty() && note && (!note->getForm() || note->getForm()->asLLSD().size() == 0))
        {
            if ((arguments.has("accept") && arguments["accept"].asBoolean())
                || arguments["button"].asString() == "close"
                || arguments["button"].asString() == "Close")
            {
                button = "close";
            }
        }
        if (!button.empty())
        {
            response[button] = true;
        }
        return response;
    }

    bool form_has_button(LLNotificationPtr note)
    {
        if (!note || !note->getForm())
        {
            return false;
        }
        const LLSD form = note->getForm()->asLLSD();
        for (S32 i = 0; i < form.size(); ++i)
        {
            if (form[i].has("name") && (!form[i].has("type") || form[i]["type"].asString() == "button"))
            {
                return true;
            }
        }
        return false;
    }

    bool answer_selects_button(const LLSD& answer, LLNotificationPtr note)
    {
        if (!form_has_button(note))
        {
            return answer.has("close") && answer["close"].asBoolean();
        }
        if (!note || !note->getForm())
        {
            return false;
        }
        const LLSD form = note->getForm()->asLLSD();
        const S32 count = form.size();
        for (S32 i = 0; i < count; ++i)
        {
            const LLSD& element = form[i];
            if (!element.has("name"))
            {
                continue;
            }
            const std::string name = element["name"].asString();
            if (answer.has(name) && answer[name].asBoolean())
            {
                return true;
            }
        }
        return false;
    }

    bool answer_accepts(const LLSD& answer, LLNotificationPtr note)
    {
        if (!form_has_button(note))
        {
            return answer.has("close") && answer["close"].asBoolean();
        }
        if (!note || !note->getForm())
        {
            return false;
        }
        const LLSD form = note->getForm()->asLLSD();
        const S32 count = form.size();
        for (S32 i = 0; i < count; ++i)
        {
            const LLSD& element = form[i];
            if (!element.has("name"))
            {
                continue;
            }
            const std::string name = element["name"].asString();
            if (answer.has(name) && answer[name].asBoolean())
            {
                return element["default"].asBoolean() || i == 0;
            }
        }
        return false;
    }

    struct PromptExpect
    {
        explicit PromptExpect(const char* owner)
        {
            leapExpectPrompt(owner);
        }
        ~PromptExpect()
        {
            leapClearExpect();
        }
    };

    bool require_user_id(LLEventAPI::Response& response, const LLUUID& id, const char* field)
    {
        if (id.isNull())
        {
            set_result(response, "rejected", std::string(field) + " must be a valid UUID");
            return false;
        }
        if (is_library_id(id) || !in_user_inventory(id))
        {
            set_result(response, "rejected", "Library and non-user Inventory UUIDs are out of scope");
            return false;
        }
        return true;
    }

    bool require_user_selection(LLEventAPI::Response& response, const uuid_vec_t& sources)
    {
        for (const LLUUID& id : sources)
        {
            if (!require_user_id(response, id, "selection"))
            {
                return false;
            }
        }
        return true;
    }

    bool require_default_list(LLEventAPI::Response& response, LLPanelMainInventory*& panel, LLInventoryPanel*& active)
    {
        panel = find_main_panel();
        if (!panel || !panel->getVisible())
        {
            set_result(response, "rejected", "inventory panel is closed");
            return false;
        }
        if (panel->isSingleFolderMode())
        {
            set_result(response, "rejected", "panel is in single-folder view");
            return false;
        }
        active = panel->getActivePanel();
        if (!active || !active->getRootFolder())
        {
            set_result(response, "rejected", "default list tree is unavailable");
            return false;
        }
        return true;
    }

    void clear_closed_continuation()
    {
        if (sContinuation.continuation_id.isNull())
        {
            return;
        }
        LLNotificationPtr note(LLNotifications::instance().find(sContinuation.notification_id));
        if (!note)
        {
            leapReleasePrompt(sContinuation.notification_id);
            sContinuation = Continuation();
        }
    }

    bool reject_open_continuation(LLEventAPI::Response& response)
    {
        clear_closed_continuation();
        if (sContinuation.continuation_id.isNull())
        {
            return false;
        }
        set_result(response, "rejected", "inventory prompt is open");
        response["continuation_id"] = sContinuation.continuation_id;
        response["notification_uuid"] = sContinuation.notification_id;
        return true;
    }

    void add_cat_info(LLEventAPI::Response& response, LLViewerInventoryCategory* cat)
    {
        response["categories"].insert(cat->getUUID().asString(),
                                      llsd::map("id", cat->getUUID(),
                                                "name", cat->getName(),
                                                "parent_id", cat->getParentUUID(),
                                                "type", LLFolderType::lookup(cat->getPreferredType())));
    }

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

    LLSD object_info(const LLUUID& id)
    {
        LLSD info;
        if (LLViewerInventoryItem* item = gInventory.getItem(id))
        {
            info["id"] = item->getUUID();
            info["name"] = item->getName();
            info["parent_id"] = item->getParentUUID();
            info["desc"] = item->getDescription();
            info["inv_type"] = LLInventoryType::lookup(item->getInventoryType());
            info["asset_type"] = LLAssetType::lookup(item->getType());
            info["creation_date"] = LLSD::Integer(item->getCreationDate());
            info["asset_id"] = item->getAssetUUID();
            info["is_link"] = item->getIsLinkType();
            info["linked_id"] = item->getLinkedUUID();
            info["kind"] = "item";
        }
        else if (LLViewerInventoryCategory* cat = gInventory.getCategory(id))
        {
            info["id"] = cat->getUUID();
            info["name"] = cat->getName();
            info["parent_id"] = cat->getParentUUID();
            info["type"] = LLFolderType::lookup(cat->getPreferredType());
            info["kind"] = "category";
            info["protected"] = gInventory.getProtectedCategories().count(id) > 0;
        }
        return info;
    }

    LLSD folder_load_state(const LLUUID& folder_id)
    {
        LLSD state;
        LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
        if (!cat)
        {
            state["present"] = false;
            return state;
        }
        state["present"] = true;
        state["complete"] = gInventory.isCategoryComplete(folder_id);
        state["server_descendents"] = cat->getDescendentCount();
        state["viewer_descendents"] = cat->getViewerDescendentCount();
        const LLViewerInventoryCategory::EFetchType fetching = cat->getFetching();
        state["fetching"] = fetching == LLViewerInventoryCategory::FETCH_NORMAL
            || fetching == LLViewerInventoryCategory::FETCH_RECURSIVE;
        state["fetch_failed"] = fetching == LLViewerInventoryCategory::FETCH_FAILED;
        return state;
    }

    LLSD user_fetch_state()
    {
        LLSD state;
        LLInventoryModelBackgroundFetch& fetch = LLInventoryModelBackgroundFetch::instance();
        state["inventory_fetch_started"] = fetch.inventoryFetchStarted();
        state["inventory_fetch_in_progress"] = fetch.inventoryFetchInProgress();
        state["inventory_fetch_completed"] = fetch.inventoryFetchCompleted();
        state["loaded_item_count"] = fetch.getLoadedUserItemCount();
        state["loaded_folder_count"] = fetch.getLoadedUserFolderCount();
        state["folder_fetch_active"] = fetch.folderFetchActive();
        state["queued_folder_fetch_count"] = fetch.getQueuedFolderFetchCount();
        state["in_flight_fetch_count"] = fetch.getInFlightFetchCount();
        state["unknown_version_folder_count"] = fetch.getUnknownVersionFolderCount();
        return state;
    }

    bool filter_layout_ready(LLInventoryPanel* panel)
    {
        if (!panel)
        {
            return false;
        }
        return panel->areViewsInitialized() && !panel->getFilter().isModified();
    }

    void collect_visible_rows(LLFolderViewFolder* folder, std::vector<LLSD>& rows)
    {
        if (!folder)
        {
            return;
        }
        for (LLView* child : *folder->getChildList())
        {
            LLFolderViewItem* item = dynamic_cast<LLFolderViewItem*>(child);
            if (!item || !item->getVisible())
            {
                continue;
            }
            const LLUUID id = view_uuid(item);
            if (id.notNull() && (is_library_id(id) || !in_user_inventory(id)))
            {
                continue;
            }
            LLFolderViewFolder* child_folder = dynamic_cast<LLFolderViewFolder*>(item);
            LLSD row;
            row["id"] = id;
            row["name"] = item->getName();
            row["kind"] = child_folder ? "folder" : "item";
            row["visible"] = item->getVisible();
            row["expanded"] = child_folder ? child_folder->isOpen() : false;
            row["selected"] = item->isSelected();
            rows.push_back(row);
            if (child_folder && child_folder->isOpen())
            {
                collect_visible_rows(child_folder, rows);
            }
        }
    }

    std::string ui_view_fingerprint(LLPanelMainInventory* panel, LLInventoryPanel* active, const std::vector<LLSD>& rows)
    {
        std::string fingerprint = active_tab_name(panel);
        if (active)
        {
            const LLInventoryFilter& filter = active->getFilter();
            fingerprint += "|" + filter.getFilterSubStringOrig();
            fingerprint += "|" + filter.getFilterUUID().asString();
            fingerprint += "|" + std::to_string(filter.getFilterLinks());
            fingerprint += "|" + std::to_string(active->getSortOrder());
        }
        for (const LLSD& row : rows)
        {
            fingerprint += "|" + row["id"].asUUID().asString();
            fingerprint += row["expanded"].asBoolean() ? ":1" : ":0";
        }
        return fingerprint;
    }

    LLFloaterLinkReplace* find_link_replace(std::string& reason)
    {
        LLFloaterLinkReplace* found = nullptr;
        U32 visible = 0;
        for (LLFloater* floater : LLFloaterReg::getFloaterList("linkreplace"))
        {
            if (!floater || !floater->getVisible())
            {
                continue;
            }
            LLFloaterLinkReplace* replace = dynamic_cast<LLFloaterLinkReplace*>(floater);
            if (!replace)
            {
                continue;
            }
            ++visible;
            found = replace;
        }
        if (visible == 0)
        {
            reason = "Replace Links floater is missing";
            return nullptr;
        }
        if (visible > 1)
        {
            reason = "Replace Links floater is ambiguous";
            return nullptr;
        }
        return found;
    }

    void fill_link_replace_state(LLEventAPI::Response& response, LLFloaterLinkReplace* floater)
    {
        const LLSD state = floater->snapshotState();
        for (LLSD::map_const_iterator it = state.beginMap(); it != state.endMap(); ++it)
        {
            response[it->first] = it->second;
        }
    }

    bool require_user_item(LLEventAPI::Response& response, const LLUUID& id)
    {
        if (!require_user_id(response, id, "item_id"))
        {
            return false;
        }
        if (gInventory.getCategory(id))
        {
            set_result(response, "rejected", "category is out of scope");
            return false;
        }
        LLViewerInventoryItem* item = gInventory.getItem(id);
        if (!item)
        {
            set_result(response, "rejected", "item is missing");
            return false;
        }
        if (item->getActualType() == LLAssetType::AT_LINK_FOLDER)
        {
            set_result(response, "rejected", "folder link is out of scope");
            return false;
        }
        return true;
    }

    LLMenuGL* visible_menu()
    {
        if (!gMenuHolder)
        {
            return nullptr;
        }
        return dynamic_cast<LLMenuGL*>(gMenuHolder->getVisibleMenu());
    }

    LLMenuGL* menu_branch(LLMenuItemGL* item)
    {
        if (!item)
        {
            return nullptr;
        }
        if (LLMenuItemBranchGL* branch = dynamic_cast<LLMenuItemBranchGL*>(item))
        {
            return branch->getBranch();
        }
        if (LLContextMenuBranch* branch = dynamic_cast<LLContextMenuBranch*>(item))
        {
            return branch->getBranch();
        }
        return nullptr;
    }

    bool submenu_is_open(LLMenuItemGL* item, LLMenuGL* branch)
    {
        if (!item || !branch)
        {
            return false;
        }
        if (LLMenuItemBranchGL* menu_item_branch = dynamic_cast<LLMenuItemBranchGL*>(item))
        {
            return menu_item_branch->isOpen();
        }
        return branch->getVisible();
    }

    bool menu_contains_menu(LLMenuGL* root, LLMenuGL* target)
    {
        if (!root || !target)
        {
            return false;
        }
        if (root == target)
        {
            return true;
        }
        const U32 count = root->getItemCount();
        for (U32 i = 0; i < count; ++i)
        {
            if (menu_contains_menu(menu_branch(root->getItem(static_cast<S32>(i))), target))
            {
                return true;
            }
        }
        return false;
    }

    LLMenuGL* bound_menu()
    {
        LLMenuGL* bound = dynamic_cast<LLMenuGL*>(sMenu.menu.get());
        if (bound && bound->getVisible())
        {
            return bound;
        }
        return visible_menu();
    }

    void collect_menu_actions(LLMenuGL* menu, LLSD& actions)
    {
        if (!menu)
        {
            return;
        }
        const U32 count = menu->getItemCount();
        for (U32 i = 0; i < count; ++i)
        {
            LLMenuItemGL* item = menu->getItem(static_cast<S32>(i));
            if (!item || !item->getVisible())
            {
                continue;
            }
            LLSD action;
            action["id"] = item->getName();
            action["label"] = item->getLabel();
            action["enabled"] = item->getEnabled();
            action["checked"] = item->getValue().asBoolean();
            LLMenuGL* branch = menu_branch(item);
            action["submenu"] = branch != nullptr;
            if (submenu_is_open(item, branch))
            {
                LLSD children = LLSD::emptyArray();
                collect_menu_actions(branch, children);
                action["items"] = children;
            }
            actions.append(action);
        }
    }

    LLMenuItemGL* find_menu_item(LLMenuGL* menu, const std::string& action_id)
    {
        if (!menu)
        {
            return nullptr;
        }
        if (LLMenuItemGL* direct = menu->getItem(action_id))
        {
            return direct;
        }
        const U32 count = menu->getItemCount();
        for (U32 i = 0; i < count; ++i)
        {
            LLMenuItemGL* item = menu->getItem(static_cast<S32>(i));
            if (LLMenuGL* branch = menu_branch(item))
            {
                if (LLMenuItemGL* found = find_menu_item(branch, action_id))
                {
                    return found;
                }
            }
        }
        return nullptr;
    }

    LLMenuItemGL* find_parent_branch(LLMenuGL* menu, const std::string& action_id)
    {
        if (!menu)
        {
            return nullptr;
        }
        const U32 count = menu->getItemCount();
        for (U32 i = 0; i < count; ++i)
        {
            LLMenuItemGL* item = menu->getItem(static_cast<S32>(i));
            LLMenuGL* branch = menu_branch(item);
            if (!branch)
            {
                continue;
            }
            if (branch->getItem(action_id) || find_menu_item(branch, action_id))
            {
                if (branch->getItem(action_id))
                {
                    return item;
                }
                if (LLMenuItemGL* nested = find_parent_branch(branch, action_id))
                {
                    return nested;
                }
                return item;
            }
        }
        return nullptr;
    }

    bool menu_token_matches(const std::string& token, LLPanelMainInventory* panel)
    {
        if (sMenu.token.isNull() || token != sMenu.token.asString())
        {
            return false;
        }
        LLMenuGL* bound = dynamic_cast<LLMenuGL*>(sMenu.menu.get());
        LLMenuGL* visible = visible_menu();
        if (!bound || !bound->getVisible() || !visible || !menu_contains_menu(bound, visible))
        {
            return false;
        }
        if (active_tab_name(panel) != sMenu.tab)
        {
            return false;
        }
        LLInventoryPanel* active = panel ? panel->getActivePanel() : nullptr;
        return selected_ids(active) == sMenu.selection;
    }

    void bind_menu(LLPanelMainInventory* panel, const std::string& kind)
    {
        sMenu.token.generate();
        sMenu.kind = kind;
        sMenu.tab = active_tab_name(panel);
        sMenu.selection = selected_ids(panel ? panel->getActivePanel() : nullptr);
        sMenu.menu = visible_menu() ? visible_menu()->getHandle() : LLHandle<LLView>();
    }

    void clear_menu_bind()
    {
        sMenu = MenuBind();
    }

    bool title_point_in_folder_view(LLFolderView* root, LLFolderViewItem* item, S32& x, S32& y)
    {
        if (!root || !item)
        {
            return false;
        }
        const S32 local_x = item->getLabelXPos() + 4;
        const S32 local_y = item->getRect().getHeight() - item->getItemHeight() / 2;
        return item->localPointToOtherView(local_x, local_y, &x, &y, root);
    }

    bool item_in_view(LLFolderView* root, LLFolderViewItem* item)
    {
        if (!root || !item)
        {
            return false;
        }
        S32 x = 0;
        S32 y = 0;
        if (!title_point_in_folder_view(root, item, x, y))
        {
            return false;
        }
        return root->getVisibleRect().pointInRect(x, y);
    }

    bool selection_contains(LLInventoryPanel* panel, const uuid_vec_t& ids)
    {
        const uuid_vec_t current = selected_ids(panel);
        if (current.size() != ids.size())
        {
            return false;
        }
        std::set<LLUUID> have(current.begin(), current.end());
        for (const LLUUID& id : ids)
        {
            if (!have.count(id))
            {
                return false;
            }
        }
        return true;
    }

    void open_ancestors(LLInventoryPanel* active, const LLUUID& id);

    bool apply_selection(LLInventoryPanel* panel, const uuid_vec_t& ids, bool replace)
    {
        LLFolderView* root = panel ? panel->getRootFolder() : nullptr;
        if (!panel || !root)
        {
            return false;
        }
        if (replace)
        {
            root->clearSelection();
        }
        bool first = replace;
        for (const LLUUID& id : ids)
        {
            LLFolderViewItem* item = panel->getItemByID(id);
            if (!item || !item->getVisible())
            {
                open_ancestors(panel, id);
                item = panel->getItemByID(id);
            }
            if (!item || !item->getVisible())
            {
                return false;
            }
            if (first)
            {
                root->setSelection(item, false, true);
                first = false;
            }
            else
            {
                root->changeSelection(item, true);
            }
        }
        root->scrollToShowSelection();
        return true;
    }

    void wait_until(ResponsePtr response,
                    F64 timeout,
                    std::function<bool(LLEventAPI::Response&)> step,
                    std::function<void(LLEventAPI::Response&)> on_timeout = nullptr)
    {
        (void)timeout;
        if (step(*response))
        {
            return;
        }
        if (on_timeout)
        {
            on_timeout(*response);
        }
        else
        {
            set_result(*response, "rejected", "not ready");
        }
    }

    LLSD ui_state_snapshot(U32 max_rows)
    {
        LLSD state;
        LLPanelMainInventory* panel = find_main_panel();
        LLFloater* floater = LLFloaterReg::findInstance("inventory");
        state["panel_visible"] = floater && floater->getVisible();
        state["user_root"] = gInventory.getRootFolderID();
        state["single_folder_mode"] = panel ? panel->isSingleFolderMode() : false;
        state["view"] = !panel ? "closed"
            : panel->isSingleFolderMode() ? "single_folder"
            : "list";
        LLInventoryPanel* filter_panel = panel ? panel->getActivePanel() : nullptr;
        state["filter"] = filter_panel ? filter_panel->getFilter().getFilterSubStringOrig() : "";
        if (filter_panel && (filter_panel->getFilter().getFilterTypes() & LLInventoryFilter::FILTERTYPE_UUID))
        {
            state["filter_uuid"] = filter_panel->getFilter().getFilterUUID();
        }
        else
        {
            state["filter_uuid"] = LLSD();
        }
        state["links_only"] = filter_panel
            && filter_panel->getFilter().getFilterLinks() == LLInventoryFilter::FILTERLINK_ONLY_LINKS;
        state["find_all_links"] = filter_panel && filter_panel->getFilter().isFindAllLinksMode();
        state["active_tab"] = active_tab_name(panel);
        LLSD tabs = LLSD::emptyArray();
        if (LLTabContainer* tab_container = filter_tabs(panel))
        {
            for (S32 i = 0; i < tab_container->getTabCount(); ++i)
            {
                LLPanel* tab_panel = tab_container->getPanelByIndex(i);
                if (!tab_panel)
                {
                    continue;
                }
                LLSD tab;
                tab["name"] = tab_panel->getName();
                tab["visible"] = tab_container->getTabVisibility(tab_panel);
                tabs.append(tab);
            }
        }
        state["tabs"] = tabs;
        LLInventoryPanel* active = panel ? panel->getActivePanel() : nullptr;
        state["sort_order"] = active ? static_cast<S32>(active->getSortOrder()) : 0;
        state["selection"] = ids_as_llsd(selected_ids(active));
        LLSD inbox_selection = LLSD::emptyArray();
        if (LLSidepanelInventory* sidepanel = LLFloaterSidePanelContainer::getPanel<LLSidepanelInventory>("inventory"))
        {
            LLInventoryPanel* inbox = sidepanel->getInboxPanel();
            if (inbox && inbox->getVisible())
            {
                inbox_selection = ids_as_llsd(selected_ids(inbox));
            }
        }
        state["inbox_selection"] = inbox_selection;
        state["load"] = user_fetch_state();
        state["filter_layout_ready"] = filter_layout_ready(active);
        std::vector<LLSD> collected;
        if (active && active->getRootFolder())
        {
            collect_visible_rows(active->getRootFolder(), collected);
        }
        const std::string fingerprint = ui_view_fingerprint(panel, active, collected);
        U32 offset = 0;
        if (!sUiCursor.empty())
        {
            const std::string::size_type split = sUiCursor.find(':');
            if (split == std::string::npos)
            {
                state["ui_cursor_error"] = "rejected";
                state["ui_cursor_reason"] = "cursor is invalid";
                return state;
            }
            const LLUUID token(sUiCursor.substr(0, split));
            if (!parse_cursor_offset(sUiCursor.substr(split + 1), offset))
            {
                state["ui_cursor_error"] = "rejected";
                state["ui_cursor_reason"] = "cursor is invalid";
                return state;
            }
            if (sUiRowView.token.isNull() || token != sUiRowView.token || fingerprint != sUiRowView.fingerprint
                || !panel || !panel->getVisible() || !active || !active->getRootFolder())
            {
                state["ui_cursor_error"] = "stale";
                state["ui_cursor_reason"] = "cursor does not match the live row view";
                return state;
            }
            if (offset > collected.size())
            {
                state["ui_cursor_error"] = "stale";
                state["ui_cursor_reason"] = "cursor does not match the live row view";
                return state;
            }
        }
        else
        {
            sUiRowView.token.generate();
            sUiRowView.fingerprint = fingerprint;
            sUiRowView.rows = collected;
        }
        LLSD rows = LLSD::emptyArray();
        const U32 end = llmin(static_cast<U32>(collected.size()), offset + max_rows);
        for (U32 i = offset; i < end; ++i)
        {
            rows.append(collected[i]);
        }
        const bool truncated = end < collected.size();
        state["rows"] = rows;
        state["truncated"] = truncated;
        if (truncated)
        {
            state["cursor"] = sUiRowView.token.asString() + ":" + llformat("%u", end);
        }
        LLFolderView* root = active ? active->getRootFolder() : nullptr;
        const bool editor_open = renamer_visible(root);
        LLSD editor;
        editor["open"] = editor_open;
        editor["target_id"] = (editor_open && root->getRenameItem()) ? view_uuid(root->getRenameItem()) : LLUUID::null;
        editor["text"] = editor_open ? root->getRenameText() : "";
        state["rename_editor"] = editor;
        LLMenuGL* menu = bound_menu();
        LLSD menu_state;
        menu_state["open"] = menu != nullptr;
        menu_state["token"] = sMenu.token;
        LLSD actions = LLSD::emptyArray();
        collect_menu_actions(menu, actions);
        menu_state["actions"] = actions;
        state["menu"] = menu_state;
        state["notifications"] = visible_notifications();
        state["clipboard"] = clipboard_state();
        if (!filter_layout_ready(active) || !LLInventoryModelBackgroundFetch::instance().inventoryFetchCompleted())
        {
            state["incomplete"] = true;
            state["message"] = INCOMPLETE_LIST_MESSAGE;
        }
        return state;
    }

    void fill_ui_state(LLEventAPI::Response& response, U32 max_rows, const std::string& cursor = std::string())
    {
        sUiCursor = cursor;
        response.setResponse(ui_state_snapshot(max_rows));
        sUiCursor.clear();
        if (response.mResp.has("ui_cursor_error"))
        {
            const std::string result = response.mResp["ui_cursor_error"].asString();
            const std::string reason = response.mResp["ui_cursor_reason"].asString();
            response.mResp.erase("ui_cursor_error");
            response.mResp.erase("ui_cursor_reason");
            response.mResp.erase("rows");
            response.mResp.erase("cursor");
            response.mResp.erase("truncated");
            set_result(response, result.c_str(), reason);
            return;
        }
        if (!response.mResp.has("result"))
        {
            const bool incomplete = response.mResp.has("incomplete") && response.mResp["incomplete"].asBoolean();
            set_result(response, incomplete ? "incomplete" : "completed");
            if (incomplete)
            {
                response["message"] = INCOMPLETE_LIST_MESSAGE;
            }
        }
    }

    bool open_context_menu_now(LLPanelMainInventory* panel, LLInventoryPanel* active, std::string& reason)
    {
        LLFolderView* root = active->getRootFolder();
        LLFolderViewItem* item = root->getCurSelectedItem();
        if (!item)
        {
            reason = "no selection";
            return false;
        }
        if (!item->getVisible())
        {
            reason = "row is filtered out";
            return false;
        }
        root->scrollToShowSelection();
        if (!item_in_view(root, item))
        {
            reason = "row is not in view";
            return false;
        }
        S32 x = 0;
        S32 y = 0;
        if (!title_point_in_folder_view(root, item, x, y))
        {
            reason = "row title is unavailable";
            return false;
        }
        const uuid_vec_t before = selected_ids(active);
        root->handleRightMouseDown(x, y, MASK_NONE);
        if (selected_ids(active) != before)
        {
            close_open_menu();
            reason = "selection changed";
            return false;
        }
        if (!visible_menu())
        {
            reason = "menu did not open";
            return false;
        }
        bind_menu(panel, "context");
        return true;
    }

    bool open_gear_menu_now(LLPanelMainInventory* panel, std::string& reason)
    {
        LLMenuButton* gear = panel->findChild<LLMenuButton>("options_gear_btn");
        if (!gear)
        {
            reason = "gear button is unavailable";
            return false;
        }
        gear->handleKeyHere(KEY_RETURN, MASK_NONE);
        if (!visible_menu())
        {
            reason = "menu did not open";
            return false;
        }
        bind_menu(panel, "gear");
        return true;
    }

    bool open_add_menu_now(LLPanelMainInventory* panel, std::string& reason)
    {
        LLButton* add = panel->findChild<LLButton>("add_btn");
        if (!add)
        {
            reason = "add button is unavailable";
            return false;
        }
        add->onCommit();
        if (!visible_menu())
        {
            reason = "menu did not open";
            return false;
        }
        bind_menu(panel, "add");
        return true;
    }

    void close_open_menu()
    {
        if (gMenuHolder)
        {
            gMenuHolder->hideMenus();
        }
        clear_menu_bind();
    }

    bool commit_named_action(LLPanelMainInventory* panel, const std::string& action_id, std::string& reason)
    {
        LLMenuGL* menu = bound_menu();
        LLMenuItemGL* item = find_menu_item(menu, action_id);
        if (!item)
        {
            reason = "menu item is missing";
            return false;
        }
        if (!item->getVisible())
        {
            if (LLMenuItemGL* parent = find_parent_branch(menu, action_id))
            {
                parent->onCommit();
                item = find_menu_item(bound_menu(), action_id);
            }
            if (!item)
            {
                reason = "menu item is missing";
                return false;
            }
        }
        if (!item->getVisible() || !item->getEnabled())
        {
            reason = "menu item is disabled";
            return false;
        }
        item->onCommit();
        return true;
    }

    bool ensure_context_menu(LLPanelMainInventory* panel, LLInventoryPanel* active, std::string& reason)
    {
        if (visible_menu() && sMenu.kind == "context" && menu_token_matches(sMenu.token.asString(), panel))
        {
            return true;
        }
        close_open_menu();
        return open_context_menu_now(panel, active, reason);
    }

    void report_menu_actions(LLEventAPI::Response& reply)
    {
        LLSD actions = LLSD::emptyArray();
        collect_menu_actions(bound_menu(), actions);
        reply["actions"] = actions;
    }

    bool commit_cut_once(LLPanelMainInventory* panel, LLInventoryPanel* active, std::string& reason, LLSD& actions)
    {
        actions = LLSD::emptyArray();
        if (!ensure_context_menu(panel, active, reason))
        {
            return false;
        }
        if (commit_named_action(panel, "Cut", reason))
        {
            return true;
        }
        if (reason == "menu item is disabled")
        {
            collect_menu_actions(bound_menu(), actions);
            reason = "Cut is disabled";
        }
        close_open_menu();
        return false;
    }

    bool claim_continuation(LLNotificationPtr note, const std::string& stage, const uuid_vec_t& ids, const LLUUID& folder_id)
    {
        clear_closed_continuation();
        if (sContinuation.continuation_id.notNull())
        {
            return false;
        }
        sContinuation.continuation_id.generate();
        sContinuation.notification_id = note->id();
        sContinuation.stage = stage;
        sContinuation.object_ids = ids;
        sContinuation.folder_id = folder_id;
        LLPanelMainInventory* panel = find_main_panel();
        sContinuation.tab = active_tab_name(panel);
        sContinuation.bind_clipboard = (stage == "Paste" || stage == "Paste As Link"
                                        || stage == "paste" || stage == "paste_link");
        sContinuation.clipboard_generation = LLClipboard::instance().getGeneration();
        sContinuation.clipboard_cut = LLClipboard::instance().isCutMode();
        if (folder_id.notNull())
        {
            sContinuation.before_children = folder_child_ids(folder_id);
        }
        leapClaimPrompt(note->id(), "inventory");
        return true;
    }

    void fill_awaiting(LLEventAPI::Response& response, LLNotificationPtr note)
    {
        set_result(response, "awaiting_input");
        response["continuation_id"] = sContinuation.continuation_id;
        response["notification_uuid"] = note->id();
        response["notification_name"] = note->getName();
        response["message"] = note->getMessage();
        response["prompt"] = notification_snapshot(note);
    }

    bool paste_stage_name(const std::string& stage)
    {
        return stage == "Paste" || stage == "Paste As Link" || stage == "paste" || stage == "paste_link";
    }

    bool paste_answer_proceeds(const LLSD& answer, LLNotificationPtr note)
    {
        if (!form_has_button(note))
        {
            return false;
        }
        return answer_accepts(answer, note);
    }

    void report_declined(LLEventAPI::Response& response, const std::string& stage)
    {
        if (paste_stage_name(stage))
        {
            set_result(response, "completed", "paste cancelled");
            return;
        }
        if (stage == "Cut")
        {
            set_result(response, "completed", "cut cancelled");
            return;
        }
        if (stage == "Rename")
        {
            set_result(response, "completed", "rename cancelled");
            return;
        }
        if (stage == "Delete")
        {
            set_result(response, "completed", "delete cancelled");
            return;
        }
        set_result(response, "completed", "action cancelled");
    }

    bool maybe_answer_prompt(LLEventAPI::Response& response,
                             const std::set<LLUUID>& before,
                             const LLSD& arguments,
                             const std::string& stage,
                             const uuid_vec_t& ids,
                             const LLUUID& folder_id)
    {
        LLNotificationPtr note = first_new_notification(before);
        if (!note)
        {
            return false;
        }
        if (!claim_continuation(note, stage, ids, folder_id))
        {
            set_result(response, "rejected", "inventory prompt is open");
            response["continuation_id"] = sContinuation.continuation_id;
            response["notification_uuid"] = sContinuation.notification_id;
            return true;
        }
        if (arguments.isDefined() && arguments.isMap() && arguments.size() > 0)
        {
            const LLSD answer = notification_response_from_arguments(arguments, note);
            if (!answer_selects_button(answer, note))
            {
                fill_awaiting(response, note);
                return true;
            }
            const bool accepted = paste_stage_name(stage)
                ? paste_answer_proceeds(answer, note)
                : answer_accepts(answer, note);
            const std::set<LLUUID> before_answer = visible_notification_ids();
            note->respond(answer);
            leapReleasePrompt(note->id());
            sContinuation = Continuation();
            if (!accepted)
            {
                report_declined(response, stage);
                return true;
            }
            LLNotificationPtr next = first_new_notification(before_answer);
            if (next)
            {
                if (!claim_continuation(next, stage, ids, folder_id))
                {
                    set_result(response, "rejected", "inventory prompt is open");
                    response["continuation_id"] = sContinuation.continuation_id;
                    response["notification_uuid"] = sContinuation.notification_id;
                    return true;
                }
                fill_awaiting(response, next);
                return true;
            }
            return false;
        }
        fill_awaiting(response, note);
        return true;
    }

    bool valid_rename(const std::string& name, std::string& reason)
    {
        if (name.empty())
        {
            reason = "name is empty";
            return false;
        }
        if (name.size() > static_cast<size_t>(DB_INV_ITEM_NAME_STR_LEN))
        {
            reason = "name is too long";
            return false;
        }
        for (unsigned char ch : name)
        {
            if (ch < 0x20 || ch > 0x7e || ch == '|')
            {
                reason = "name has a disallowed character";
                return false;
            }
        }
        return true;
    }

    bool clipboard_holds(const uuid_vec_t& ids, bool cut)
    {
        if (LLClipboard::instance().isCutMode() != cut)
        {
            return false;
        }
        for (const LLUUID& id : ids)
        {
            if (!LLClipboard::instance().isOnClipboard(id))
            {
                return false;
            }
        }
        return !ids.empty();
    }

    std::set<LLUUID> folder_child_ids(const LLUUID& folder_id)
    {
        std::set<LLUUID> ids;
        LLInventoryModel::cat_array_t* cats = nullptr;
        LLInventoryModel::item_array_t* items = nullptr;
        gInventory.getDirectDescendentsOf(folder_id, cats, items);
        if (cats)
        {
            for (const auto& cat : *cats)
            {
                if (cat)
                {
                    ids.insert(cat->getUUID());
                }
            }
        }
        if (items)
        {
            for (const auto& item : *items)
            {
                if (item)
                {
                    ids.insert(item->getUUID());
                }
            }
        }
        return ids;
    }

    LLUUID object_parent(const LLUUID& id)
    {
        if (LLViewerInventoryItem* item = gInventory.getItem(id))
        {
            return item->getParentUUID();
        }
        if (LLViewerInventoryCategory* cat = gInventory.getCategory(id))
        {
            return cat->getParentUUID();
        }
        return LLUUID::null;
    }

    void open_ancestors(LLInventoryPanel* active, const LLUUID& id)
    {
        std::vector<LLUUID> chain;
        for (LLUUID parent = object_parent(id); parent.notNull() && chain.size() < 64; parent = object_parent(parent))
        {
            chain.push_back(parent);
        }
        for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        {
            LLFolderViewFolder* folder = active->getFolderByID(*it);
            if (folder && !folder->isOpen())
            {
                folder->setOpen(true);
            }
        }
    }

    bool object_present(const LLUUID& id)
    {
        return gInventory.getItem(id) || gInventory.getCategory(id);
    }

    bool object_in_trash(const LLUUID& id)
    {
        const LLUUID trash_id = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
        return trash_id.notNull() && (id == trash_id || gInventory.isObjectDescendentOf(id, trash_id));
    }

    bool prepare_rows_for_menu(LLInventoryPanel* active,
                               const uuid_vec_t& ids,
                               bool replace,
                               std::string& reason)
    {
        if (!filter_layout_ready(active))
        {
            reason = "layout is not ready";
            return false;
        }
        if (!ids.empty())
        {
            if (!apply_selection(active, ids, replace) || !selection_contains(active, ids))
            {
                reason = "selection is not ready";
                return false;
            }
        }
        LLFolderView* root = active ? active->getRootFolder() : nullptr;
        if (!root)
        {
            reason = "default list tree is unavailable";
            return false;
        }
        root->scrollToShowSelection();
        LLFolderViewItem* menu_row = root->getCurSelectedItem();
        if (!menu_row || !menu_row->isSelected() || !item_in_view(root, menu_row))
        {
            reason = "row is not in view";
            return false;
        }
        for (LLFolderViewItem* item : root->getSelectedItems())
        {
            if (!item || !item->isSelected())
            {
                reason = "selection is not ready";
                return false;
            }
        }
        return true;
    }

    bool waitable_row_reason(const std::string& reason)
    {
        return reason == "layout is not ready"
            || reason == "selection is not ready"
            || reason == "row is not in view";
    }

    void fill_paste_observation(LLEventAPI::Response& reply,
                                const LLUUID& folder_id,
                                const std::set<LLUUID>& before_children)
    {
        reply["folder_id"] = folder_id;
        reply["clipboard"] = clipboard_state();
        reply["load"] = folder_load_state(folder_id);
        const std::set<LLUUID> after = folder_child_ids(folder_id);
        bool saw_new = false;
        for (const LLUUID& id : after)
        {
            if (!before_children.count(id))
            {
                saw_new = true;
                break;
            }
        }
        if (saw_new && gInventory.isCategoryComplete(folder_id))
        {
            set_result(reply, "completed");
            return;
        }
        set_result(reply, "completed_partial");
        reply["message"] = PASTE_PARTIAL_MESSAGE;
    }

    bool renamer_visible(LLFolderView* root)
    {
        return root && root->getRenamer() && root->getRenamer()->getVisible();
    }

    bool is_created_folder(const LLUUID& created, const LLUUID& dest, const std::set<LLUUID>& before_children)
    {
        if (created.isNull() || created == dest || before_children.count(created))
        {
            return false;
        }
        if (!gInventory.getCategory(created) || !in_user_inventory(created))
        {
            return false;
        }
        const LLUUID parent = dest.notNull() ? dest : gInventory.getRootFolderID();
        return object_parent(created) == parent;
    }

    LLUUID find_new_child_folder(const LLUUID& dest, const std::set<LLUUID>& before_children)
    {
        const LLUUID parent = dest.notNull() ? dest : gInventory.getRootFolderID();
        LLUUID found;
        for (const LLUUID& id : folder_child_ids(parent))
        {
            if (!is_created_folder(id, dest, before_children))
            {
                continue;
            }
            if (found.notNull())
            {
                return LLUUID::null;
            }
            found = id;
        }
        return found;
    }

    bool close_unchanged_renamer(LLFolderView* root)
    {
        if (!renamer_visible(root) || !root->getRenameItem())
        {
            return true;
        }
        const LLUUID editor_id = view_uuid(root->getRenameItem());
        const std::string current_name = object_info(editor_id)["name"].asString();
        if (root->getRenameText() != current_name)
        {
            return false;
        }
        root->finishRenamingItem();
        return !renamer_visible(root);
    }

    bool delete_finished(const uuid_vec_t& sources)
    {
        if (sources.empty())
        {
            return false;
        }
        for (const LLUUID& id : sources)
        {
            if (object_present(id) && !object_in_trash(id))
            {
                return false;
            }
        }
        return true;
    }

    std::string tab_panel_name(const std::string& tab)
    {
        std::string lower = tab;
        LLStringUtil::toLower(lower);
        if (lower == "inventory" || lower == "all items")
        {
            return "All Items";
        }
        if (lower == "recent" || lower == "recent items")
        {
            return "Recent Items";
        }
        if (lower == "worn" || lower == "worn items")
        {
            return "Worn Items";
        }
        if (lower == "favorites")
        {
            return "Favorites";
        }
        return tab;
    }

    const char* show_tab_item(const std::string& panel_name)
    {
        if (panel_name == "Recent Items")
        {
            return "recent_tab";
        }
        if (panel_name == "Worn Items")
        {
            return "worn_tab";
        }
        if (panel_name == "Favorites")
        {
            return "favorites_tab";
        }
        return nullptr;
    }
}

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

    add("openPanel", "Open the default inventory floater.",
        &LLInventoryListener::openPanel, llsd::map("reply", LLSD()));
    add("getUIState", "Return bounded live inventory UI state.",
        &LLInventoryListener::getUIState, llsd::map("reply", LLSD()));
    add("getRoot", "Return the user Inventory root UUID.",
        &LLInventoryListener::getRoot, llsd::map("reply", LLSD()));
    add("getUserItemsInfo", "Return scoped user-Inventory info for item_ids.",
        &LLInventoryListener::getUserItemsInfo, llsd::map("item_ids", LLSD(), "reply", LLSD()));
    add("getUserDirectDescendants", "Return a bounded page of scoped user-Inventory children.",
        &LLInventoryListener::getUserDirectDescendants, llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("expandFolder", "Expand one folder.",
        &LLInventoryListener::expandFolder, llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("collapseFolder", "Collapse one folder.",
        &LLInventoryListener::collapseFolder, llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("setFilter", "Set the filter on the active inventory tab.",
        &LLInventoryListener::setFilter, llsd::map("filter", LLSD(), "reply", LLSD()));
    add("setTab", "Select Inventory, Recent, Worn, or Favorites.",
        &LLInventoryListener::setTab, llsd::map("tab", LLSD(), "reply", LLSD()));
    add("getLoadState", "Report folder, item, and user-inventory load state.",
        &LLInventoryListener::getLoadState, llsd::map("reply", LLSD()));
    add("setSort", "Set sort flags to the requested values.",
        &LLInventoryListener::setSort, llsd::map("reply", LLSD()));
    add("selectObjects", "Replace selection.",
        &LLInventoryListener::selectObjects, llsd::map("object_ids", LLSD(), "reply", LLSD()));
    add("addToSelection", "Add to selection.",
        &LLInventoryListener::addToSelection, llsd::map("object_ids", LLSD(), "reply", LLSD()));
    add("removeFromSelection", "Remove from selection.",
        &LLInventoryListener::removeFromSelection, llsd::map("object_ids", LLSD(), "reply", LLSD()));
    add("openMenu", "Open the real context, gear, or Add menu.",
        &LLInventoryListener::openMenu, llsd::map("reply", LLSD()));
    add("getContextActions", "Read the open real menu bound to that token.",
        &LLInventoryListener::getContextActions, llsd::map("menu_token", LLSD(), "reply", LLSD()));
    add("invokeContextAction", "Commit one enabled item on the bound menu.",
        &LLInventoryListener::invokeContextAction, llsd::map("menu_token", LLSD(), "action_id", LLSD(), "reply", LLSD()));
    add("closeMenu", "Close the open menu.",
        &LLInventoryListener::closeMenu, llsd::map("reply", LLSD()));
    add("continueAction", "Answer a prompt owned by an inventory command.",
        &LLInventoryListener::continueAction, llsd::map("continuation_id", LLSD(), "reply", LLSD()));
    add("renameObject", "Rename one inventory object.",
        &LLInventoryListener::renameObject, llsd::map("object_id", LLSD(), "name", LLSD(), "reply", LLSD()));
    add("createFolder", "Create a folder.",
        &LLInventoryListener::createFolder, llsd::map("name", LLSD(), "reply", LLSD()));
    add("deleteSelection", "Delete the current selection.",
        &LLInventoryListener::deleteSelection, llsd::map("reply", LLSD()));
    add("copySelection", "Commit Copy on the current selection.",
        &LLInventoryListener::copySelection, llsd::map("reply", LLSD()));
    add("cutSelection", "Commit Cut on the current selection.",
        &LLInventoryListener::cutSelection, llsd::map("reply", LLSD()));
    add("pasteInto", "Commit Paste into the destination folder.",
        &LLInventoryListener::pasteInto, llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("pasteLinkInto", "Commit Paste As Link into the destination folder.",
        &LLInventoryListener::pasteLinkInto, llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("protectFolder", "Commit Protect on a folder.",
        &LLInventoryListener::protectFolder, llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("unprotectFolder", "Commit Unprotect on a folder.",
        &LLInventoryListener::unprotectFolder, llsd::map("folder_id", LLSD(), "reply", LLSD()));
    add("getPermissions", "Read modify, copy, and transfer flags.",
        &LLInventoryListener::getPermissions, llsd::map("object_id", LLSD(), "reply", LLSD()));
    add("resolveLink", "Resolve one inventory link.",
        &LLInventoryListener::resolveLink, llsd::map("object_id", LLSD(), "reply", LLSD()));
    add("getLinkReplaceState", "Return live Replace Links floater state.",
        &LLInventoryListener::getLinkReplaceState, llsd::map("reply", LLSD()));
    add("setLinkReplaceSource", "Assign one user-inventory item as the Replace Links source.",
        &LLInventoryListener::setLinkReplaceSource, llsd::map("item_id", LLSD(), "reply", LLSD()));
    add("setLinkReplaceTarget", "Assign one user-inventory item as the Replace Links target.",
        &LLInventoryListener::setLinkReplaceTarget, llsd::map("item_id", LLSD(), "reply", LLSD()));
    add("setLinkReplaceDeleteOnly", "Set the Replace Links delete-only check.",
        &LLInventoryListener::setLinkReplaceDeleteOnly, llsd::map("enabled", LLSD(), "reply", LLSD()));
    add("refreshLinkReplace", "Refresh the Replace Links count.",
        &LLInventoryListener::refreshLinkReplace, llsd::map("reply", LLSD()));
    add("startLinkReplace", "Commit Start on the Replace Links floater.",
        &LLInventoryListener::startLinkReplace, llsd::map("reply", LLSD()));
    add("stopLinkReplace", "Commit Stop on the Replace Links floater.",
        &LLInventoryListener::stopLinkReplace, llsd::map("reply", LLSD()));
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
        INCLUDE_LINKS,
        EXCLUDE_LINKS,
        ONLY_LINKS
    };

    LLFilteredCollector(LLSD const &data);
    virtual ~LLFilteredCollector() {}
    virtual bool operator()(LLInventoryCategory *cat, LLInventoryItem *item) override;
    virtual bool exceedsLimit() override
    {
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

void LLInventoryListener::openPanel(LLSD const &data)
{
    ResponsePtr response = std::make_shared<Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    wait_until(response, UI_WAIT_SECONDS, [](Response& reply)
    {
        LLFloaterReg::showInstance("inventory");
        LLPanelMainInventory* panel = find_main_panel();
        if (!panel)
        {
            return false;
        }
        if (panel->isSingleFolderMode())
        {
            panel->onViewModeClick();
        }
        if (panel->isSingleFolderMode() || !panel->getVisible()
            || !panel->getActivePanel() || !panel->getActivePanel()->getRootFolder())
        {
            return false;
        }
        fill_ui_state(reply, MAX_UI_STATE_ROWS);
        set_result(reply, "completed");
        return true;
    });
}

void LLInventoryListener::getUIState(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    U32 max_rows = MAX_UI_STATE_ROWS;
    if (data.has("max_rows"))
    {
        if (!data["max_rows"].isInteger())
        {
            set_result(response, "rejected", "max_rows must be between 1 and 100");
            return;
        }
        const S32 requested = data["max_rows"].asInteger();
        if (requested < 1 || requested > static_cast<S32>(MAX_UI_STATE_ROWS))
        {
            set_result(response, "rejected", "max_rows must be between 1 and 100");
            return;
        }
        max_rows = static_cast<U32>(requested);
    }
    std::string cursor;
    if (data.has("cursor"))
    {
        if (!data["cursor"].isString() || data["cursor"].asString().empty())
        {
            set_result(response, "rejected", "cursor is invalid");
            return;
        }
        cursor = data["cursor"].asString();
    }
    fill_ui_state(response, max_rows, cursor);
}

void LLInventoryListener::getRoot(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    const LLUUID root = gInventory.getRootFolderID();
    if (root.isNull())
    {
        set_result(response, "rejected", "user Inventory root is unavailable");
        return;
    }
    set_result(response, "completed");
    response["root_id"] = root;
}

void LLInventoryListener::getUserItemsInfo(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    uuid_vec_t ids = LLSDParam<uuid_vec_t>(data["item_ids"]);
    LLSD items = LLSD::emptyArray();
    for (const LLUUID& id : ids)
    {
        if (!require_user_id(response, id, "item_ids"))
        {
            return;
        }
        LLSD info = object_info(id);
        if (!info.size())
        {
            set_result(response, "incomplete", "item is still loading");
            response["message"] = INCOMPLETE_LIST_MESSAGE;
            response["missing_id"] = id;
            return;
        }
        items.append(info);
    }
    set_result(response, "completed");
    response["items"] = items;
}

void LLInventoryListener::getUserDirectDescendants(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    const LLUUID folder_id(data["folder_id"].asUUID());
    if (!require_user_id(response, folder_id, "folder_id"))
    {
        return;
    }
    LLViewerInventoryCategory* cat = gInventory.getCategory(folder_id);
    if (!cat)
    {
        set_result(response, "rejected", "folder is missing");
        return;
    }

    gInventory.fetchDescendentsOf(folder_id);
    LLInventoryModel::cat_array_t* cats = nullptr;
    LLInventoryModel::item_array_t* items = nullptr;
    gInventory.getDirectDescendentsOf(folder_id, cats, items);

    std::vector<LLUUID> children;
    if (cats)
    {
        for (auto& child : *cats)
        {
            children.push_back(child->getUUID());
        }
    }
    if (items)
    {
        for (auto& child : *items)
        {
            children.push_back(child->getUUID());
        }
    }

    U32 limit = MAX_DESCENDANT_PAGE;
    if (data["limit"].isInteger())
    {
        limit = static_cast<U32>(llclamp(data["limit"].asInteger(), 1, static_cast<S32>(MAX_DESCENDANT_PAGE)));
    }
    U32 cursor = 0;
    if (data["cursor"].isDefined())
    {
        if (!data["cursor"].isString() || !parse_cursor_offset(data["cursor"].asString(), cursor))
        {
            set_result(response, "rejected", "cursor is invalid");
            return;
        }
    }

    LLSD page = LLSD::emptyArray();
    const U32 end = llmin(static_cast<U32>(children.size()), cursor + limit);
    for (U32 i = cursor; i < end; ++i)
    {
        if (!in_user_inventory(children[i]))
        {
            continue;
        }
        page.append(object_info(children[i]));
    }

    const bool complete = gInventory.isCategoryComplete(folder_id);
    const bool truncated = end < children.size();
    response["folder_id"] = folder_id;
    response["children"] = page;
    response["truncated"] = truncated;
    response["load"] = folder_load_state(folder_id);
    if (truncated)
    {
        response["cursor"] = llformat("%u", end);
    }
    if (!complete)
    {
        set_result(response, "incomplete");
        response["message"] = INCOMPLETE_LIST_MESSAGE;
    }
    else
    {
        set_result(response, "completed");
    }
}

void LLInventoryListener::expandFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    LLPanelMainInventory* panel = nullptr;
    LLInventoryPanel* active = nullptr;
    if (!require_default_list(response, panel, active))
    {
        return;
    }
    const LLUUID folder_id(data["folder_id"].asUUID());
    if (!require_user_id(response, folder_id, "folder_id"))
    {
        return;
    }
    LLFolderViewFolder* folder = active->getFolderByID(folder_id);
    if (!folder)
    {
        set_result(response, "rejected", "folder is unloaded or filtered out");
        return;
    }
    folder->setOpen(true);
    set_result(response, "completed");
    response["folder_id"] = folder_id;
    response["expanded"] = folder->isOpen();
}

void LLInventoryListener::collapseFolder(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    LLPanelMainInventory* panel = nullptr;
    LLInventoryPanel* active = nullptr;
    if (!require_default_list(response, panel, active))
    {
        return;
    }
    const LLUUID folder_id(data["folder_id"].asUUID());
    if (!require_user_id(response, folder_id, "folder_id"))
    {
        return;
    }
    LLFolderViewFolder* folder = active->getFolderByID(folder_id);
    if (!folder)
    {
        set_result(response, "rejected", "folder is unloaded or filtered out");
        return;
    }
    folder->setOpen(false);
    set_result(response, "completed");
    response["folder_id"] = folder_id;
    response["expanded"] = folder->isOpen();
}

void LLInventoryListener::setFilter(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    LLPanelMainInventory* panel = nullptr;
    LLInventoryPanel* active = nullptr;
    if (!require_default_list(response, panel, active))
    {
        return;
    }
    if (!data["filter"].isString())
    {
        set_result(response, "rejected", "filter must be a string");
        return;
    }
    const std::string filter = data["filter"].asString();
    if (LLFilterEditor* editor = panel->findChild<LLFilterEditor>("inventory search editor"))
    {
        editor->setText(filter);
    }
    panel->onFilterEdit(filter);
    set_result(response, filter_layout_ready(active) ? "completed" : "incomplete");
    if (!filter_layout_ready(active))
    {
        response["message"] = INCOMPLETE_LIST_MESSAGE;
    }
    response["filter"] = active ? active->getFilter().getFilterSubStringOrig() : "";
    response["active_tab"] = active_tab_name(panel);
}

void LLInventoryListener::setTab(LLSD const &data)
{
    ResponsePtr response = std::make_shared<Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    const std::string requested = data["tab"].asString();
    auto showed = std::make_shared<bool>(false);
    wait_until(response, UI_WAIT_SECONDS, [requested, showed](Response& reply)
    {
        if (reject_open_continuation(reply))
        {
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            return true;
        }
        const std::string panel_name = tab_panel_name(requested);
        LLTabContainer* tabs = filter_tabs(panel);
        if (!tabs)
        {
            set_result(reply, "rejected", "tab container is unavailable");
            return true;
        }
        LLPanel* target = tabs->getPanelByName(panel_name);
        if (!target)
        {
            set_result(reply, "rejected", "tab is unknown");
            return true;
        }
        if (!tabs->getTabVisibility(target))
        {
            const char* show_item = show_tab_item(panel_name);
            if (!show_item)
            {
                set_result(reply, "rejected", "tab is unknown");
                return true;
            }
            if (!*showed)
            {
                std::string reason;
                close_open_menu();
                if (!open_gear_menu_now(panel, reason) || !commit_named_action(panel, show_item, reason))
                {
                    if (reason == "menu item is disabled")
                    {
                        report_menu_actions(reply);
                    }
                    close_open_menu();
                    set_result(reply, "rejected", reason);
                    return true;
                }
                close_open_menu();
                *showed = true;
            }
            target = tabs->getPanelByName(panel_name);
            if (!target || !tabs->getTabVisibility(target))
            {
                return false;
            }
        }
        if (!tabs->selectTabByName(panel_name))
        {
            set_result(reply, "rejected", "tab did not select");
            return true;
        }
        set_result(reply, "completed");
        reply["active_tab"] = active_tab_name(panel);
        LLInventoryPanel* filter_panel = panel->getActivePanel();
        reply["filter"] = filter_panel ? filter_panel->getFilter().getFilterSubStringOrig() : "";
        return true;
    }, [showed](Response& reply)
    {
        if (*showed)
        {
            set_result(reply, "dispatched", "tab show ran and the tab is not yet visible");
            return;
        }
        set_result(reply, "rejected", "not ready");
    });
}

void LLInventoryListener::getLoadState(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    set_result(response, "completed");
    response["user_inventory"] = user_fetch_state();
    LLPanelMainInventory* panel = find_main_panel();
    LLInventoryPanel* active = panel ? panel->getActivePanel() : nullptr;
    response["filter_layout_ready"] = filter_layout_ready(active);
    if (data.has("folder_id"))
    {
        const LLUUID folder_id(data["folder_id"].asUUID());
        if (!require_user_id(response, folder_id, "folder_id"))
        {
            return;
        }
        response["folder"] = folder_load_state(folder_id);
        if (!gInventory.getCategory(folder_id))
        {
            set_result(response, "rejected", "folder is missing");
            return;
        }
        if (!gInventory.isCategoryComplete(folder_id))
        {
            gInventory.fetchDescendentsOf(folder_id);
            set_result(response, "incomplete");
            response["message"] = INCOMPLETE_LIST_MESSAGE;
        }
    }
    if (data.has("item_id"))
    {
        const LLUUID item_id(data["item_id"].asUUID());
        if (!require_user_id(response, item_id, "item_id"))
        {
            return;
        }
        LLSD item;
        item["present"] = gInventory.getItem(item_id) != nullptr || gInventory.getCategory(item_id) != nullptr;
        item["loading"] = !item["present"].asBoolean();
        response["item"] = item;
        if (item["loading"].asBoolean())
        {
            set_result(response, "incomplete");
            response["message"] = INCOMPLETE_LIST_MESSAGE;
        }
    }
}

void LLInventoryListener::setSort(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    LLPanelMainInventory* panel = nullptr;
    LLInventoryPanel* active = nullptr;
    if (!require_default_list(response, panel, active))
    {
        return;
    }

    auto commit_sort_item = [&](const char* item_name, std::string& reason) -> bool
    {
        close_open_menu();
        if (!open_gear_menu_now(panel, reason))
        {
            return false;
        }
        LLMenuItemGL* sorting = find_menu_item(bound_menu(), "sorting_menu");
        if (!sorting)
        {
            sorting = find_menu_item(bound_menu(), "Sorting");
        }
        if (sorting && menu_branch(sorting))
        {
            sorting->onCommit();
        }
        return commit_named_action(panel, item_name, reason);
    };

    std::string reason;
    U32 sort_order = active->getSortOrder();
    if (data.has("sort_by"))
    {
        std::string sort_by = data["sort_by"].asString();
        LLStringUtil::toLower(sort_by);
        const bool want_date = sort_by == "date" || sort_by == "recent" || sort_by == "most recent";
        const bool is_date = (sort_order & LLInventoryFilter::SO_DATE) != 0;
        if (want_date != is_date)
        {
            if (!commit_sort_item(want_date ? "sort_by_recent" : "sort_by_name", reason))
            {
                if (reason == "menu item is disabled")
                {
                    report_menu_actions(response);
                }
                set_result(response, "rejected", reason);
                close_open_menu();
                return;
            }
        }
    }
    sort_order = active->getSortOrder();
    if (data.has("folders_always_by_name"))
    {
        const bool want = data["folders_always_by_name"].asBoolean();
        const bool have = (sort_order & LLInventoryFilter::SO_FOLDERS_BY_NAME) != 0;
        if (want != have)
        {
            if (!commit_sort_item("sort_folders_by_name", reason))
            {
                if (reason == "menu item is disabled")
                {
                    report_menu_actions(response);
                }
                set_result(response, "rejected", reason);
                close_open_menu();
                return;
            }
        }
    }
    sort_order = active->getSortOrder();
    if (data.has("system_folders_to_top"))
    {
        const bool want = data["system_folders_to_top"].asBoolean();
        const bool have = (sort_order & LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP) != 0;
        if (want != have)
        {
            if (!commit_sort_item("sort_system_folders_to_top", reason))
            {
                if (reason == "menu item is disabled")
                {
                    report_menu_actions(response);
                }
                set_result(response, "rejected", reason);
                close_open_menu();
                return;
            }
        }
    }
    close_open_menu();
    sort_order = active->getSortOrder();
    set_result(response, "completed");
    response["sort_order"] = static_cast<S32>(sort_order);
    response["sort_by"] = (sort_order & LLInventoryFilter::SO_DATE) ? "date" : "name";
    response["folders_always_by_name"] = (sort_order & LLInventoryFilter::SO_FOLDERS_BY_NAME) != 0;
    response["system_folders_to_top"] = (sort_order & LLInventoryFilter::SO_SYSTEM_FOLDERS_TO_TOP) != 0;
}

static void run_selection(LLSD const& data, bool replace, bool remove)
{
    auto response = std::make_shared<LLEventAPI::Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    uuid_vec_t ids = LLSDParam<uuid_vec_t>(data["object_ids"]);
    wait_until(response, UI_WAIT_SECONDS, [ids, replace, remove](LLEventAPI::Response& reply)
    {
        if (reject_open_continuation(reply))
        {
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            return true;
        }
        for (const LLUUID& id : ids)
        {
            if (!require_user_id(reply, id, "object_ids"))
            {
                return true;
            }
        }
        if (remove)
        {
            LLFolderView* root = active->getRootFolder();
            if (!root->getAllowMultiSelect())
            {
                set_result(reply, "rejected", "inventory list does not allow multi-select");
                return true;
            }
            for (const LLUUID& id : ids)
            {
                if (LLFolderViewItem* item = active->getItemByID(id))
                {
                    root->changeSelection(item, false);
                }
            }
        }
        else if (!apply_selection(active, ids, replace))
        {
            return false;
        }
        if (!remove && !selection_contains(active, ids) && replace)
        {
            return false;
        }
        set_result(reply, "completed");
        reply["selection"] = ids_as_llsd(selected_ids(active));
        return true;
    });
}

void LLInventoryListener::selectObjects(LLSD const &data)
{
    run_selection(data, true, false);
}

void LLInventoryListener::addToSelection(LLSD const &data)
{
    run_selection(data, false, false);
}

void LLInventoryListener::removeFromSelection(LLSD const &data)
{
    run_selection(data, false, true);
}

void LLInventoryListener::openMenu(LLSD const &data)
{
    ResponsePtr response = std::make_shared<Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    std::string kind = data.has("menu") ? data["menu"].asString() : "context";
    LLStringUtil::toLower(kind);
    wait_until(response, UI_WAIT_SECONDS, [kind](Response& reply)
    {
        if (reject_open_continuation(reply))
        {
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            return true;
        }
        close_open_menu();
        std::string reason;
        bool opened = false;
        if (kind == "gear")
        {
            opened = open_gear_menu_now(panel, reason);
        }
        else if (kind == "add")
        {
            opened = open_add_menu_now(panel, reason);
        }
        else
        {
            opened = open_context_menu_now(panel, active, reason);
        }
        if (!opened)
        {
            if (reason == "row is not in view")
            {
                return false;
            }
            set_result(reply, reason == "selection changed" ? "stale" : "rejected", reason);
            return true;
        }
        set_result(reply, "completed");
        reply["menu_token"] = sMenu.token;
        reply["menu"] = sMenu.kind;
        LLSD actions = LLSD::emptyArray();
        collect_menu_actions(bound_menu(), actions);
        reply["actions"] = actions;
        return true;
    });
}

void LLInventoryListener::getContextActions(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    LLPanelMainInventory* panel = find_main_panel();
    const std::string token = data["menu_token"].asString();
    if (!menu_token_matches(token, panel))
    {
        set_result(response, "stale", "menu token does not match the live menu");
        return;
    }
    LLSD actions = LLSD::emptyArray();
    collect_menu_actions(bound_menu(), actions);
    const bool incomplete = panel && panel->getActivePanel() && !filter_layout_ready(panel->getActivePanel());
    set_result(response, incomplete ? "incomplete" : "completed");
    if (incomplete)
    {
        response["message"] = INCOMPLETE_LIST_MESSAGE;
    }
    response["menu_token"] = sMenu.token;
    response["actions"] = actions;
}

void LLInventoryListener::invokeContextAction(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    LLPanelMainInventory* panel = find_main_panel();
    const std::string token = data["menu_token"].asString();
    const std::string action_id = data["action_id"].asString();
    if (!menu_token_matches(token, panel))
    {
        set_result(response, "stale", "menu token does not match the live menu");
        return;
    }
    if (action_id == "library" || action_id == "Show Library")
    {
        set_result(response, "unsupported", "Show Library is out of user Inventory scope");
        return;
    }
    if (action_id == "Find Original")
    {
        LLInventoryPanel* active = panel ? panel->getActivePanel() : nullptr;
        const uuid_vec_t selection = selected_ids(active);
        if (selection.size() != 1)
        {
            set_result(response, "rejected", "Find Original needs one selected link");
            return;
        }
        if (!require_user_id(response, selection.front(), "selection"))
        {
            return;
        }
        LLViewerInventoryItem* item = gInventory.getItem(selection.front());
        if (!item || !item->getIsLinkType())
        {
            set_result(response, "rejected", "Find Original needs one unbroken link");
            return;
        }
        const LLUUID original_id = item->getLinkedUUID();
        if (original_id.isNull() || !gInventory.getObject(original_id))
        {
            set_result(response, "rejected", "Find Original needs one unbroken link");
            return;
        }
        if (is_library_id(original_id) || !in_user_inventory(original_id))
        {
            set_result(response, "unsupported", "resolved target is out of user Inventory scope");
            return;
        }
    }
    if (LLInventoryPanel* active = panel ? panel->getActivePanel() : nullptr)
    {
        if (!require_user_selection(response, selected_ids(active)))
        {
            return;
        }
    }
    const std::set<LLUUID> before = visible_notification_ids();
    std::string reason;
    PromptExpect expect("inventory");
    if (!commit_named_action(panel, action_id, reason))
    {
        set_result(response, "rejected", reason);
        if (reason == "menu item is disabled")
        {
            report_menu_actions(response);
        }
        return;
    }
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    LLUUID prompt_folder = LLUUID::null;
    if (action_id == "Paste" || action_id == "Paste As Link")
    {
        const uuid_vec_t selection = selected_ids(panel->getActivePanel());
        if (selection.size() == 1)
        {
            prompt_folder = selection.front();
        }
    }
    if (maybe_answer_prompt(response, before, arguments, action_id, selected_ids(panel->getActivePanel()), prompt_folder))
    {
        return;
    }
    LLMenuItemGL* item = find_menu_item(bound_menu(), action_id);
    if (item && menu_branch(item))
    {
        set_result(response, "completed");
        response["action_id"] = action_id;
        response["label"] = item->getLabel();
        return;
    }
    if (action_id == "Replace Links" || action_id == "Find Original")
    {
        set_result(response, "dispatched");
        response["action_id"] = action_id;
        return;
    }
    set_result(response, visible_menu() ? "dispatched" : "completed");
    response["action_id"] = action_id;
}

void LLInventoryListener::closeMenu(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (data.has("menu_token") && sMenu.token.notNull() && data["menu_token"].asString() != sMenu.token.asString())
    {
        set_result(response, "stale", "menu token does not match the live menu");
        return;
    }
    close_open_menu();
    set_result(response, "completed");
}

void LLInventoryListener::continueAction(LLSD const &data)
{
    ResponsePtr response = std::make_shared<Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    const LLUUID continuation_id(data["continuation_id"].asUUID());
    clear_closed_continuation();
    if (sContinuation.continuation_id.isNull() || continuation_id != sContinuation.continuation_id)
    {
        set_result(*response, "stale", "continuation does not match");
        return;
    }
    LLNotificationPtr note(LLNotifications::instance().find(sContinuation.notification_id));
    if (!note)
    {
        leapReleasePrompt(sContinuation.notification_id);
        sContinuation = Continuation();
        set_result(*response, "stale", "prompt is no longer open");
        return;
    }
    if (sContinuation.stage == "Replace Links")
    {
        LLFloater* bound = sContinuation.floater.get();
        LLFloaterLinkReplace* floater = dynamic_cast<LLFloaterLinkReplace*>(bound);
        if (!floater || !floater->getVisible())
        {
            set_result(*response, "stale", "floater changed");
            return;
        }
        if (!floater->inputsMatch(sContinuation.source_id, sContinuation.target_id,
                                  sContinuation.delete_only, sContinuation.input_revision))
        {
            set_result(*response, "stale", "inputs changed");
            return;
        }
        const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
        const LLSD answer = notification_response_from_arguments(arguments, note);
        if (!answer.isMap() || answer.size() == 0)
        {
            set_result(*response, "rejected", "answer is empty");
            return;
        }
        if (!answer_selects_button(answer, note))
        {
            set_result(*response, "rejected", "answer does not select a prompt button");
            return;
        }
        const bool accepted = answer_accepts(answer, note);
        note->respond(answer);
        leapReleasePrompt(note->id());
        sContinuation = Continuation();
        fill_link_replace_state(*response, floater);
        if (!accepted)
        {
            set_result(*response, "completed", "action cancelled");
            return;
        }
        set_result(*response, "dispatched");
        return;
    }
    LLPanelMainInventory* panel = find_main_panel();
    LLInventoryPanel* active = panel ? panel->getActivePanel() : nullptr;
    if (!panel || !panel->getVisible() || panel->isSingleFolderMode() || !active || !active->getRootFolder())
    {
        set_result(*response, "stale", "panel changed");
        return;
    }
    if (active_tab_name(panel) != sContinuation.tab)
    {
        set_result(*response, "stale", "tab changed");
        return;
    }
    if (sContinuation.folder_id.notNull()
        && (is_library_id(sContinuation.folder_id) || !in_user_inventory(sContinuation.folder_id)))
    {
        set_result(*response, "stale", "folder changed");
        return;
    }
    const bool paste_stage = paste_stage_name(sContinuation.stage);
    if (!sContinuation.object_ids.empty() && selected_ids(active) != sContinuation.object_ids && !paste_stage)
    {
        set_result(*response, "stale", "selection changed");
        return;
    }
    if (sContinuation.bind_clipboard
        && (LLClipboard::instance().getGeneration() != sContinuation.clipboard_generation
            || LLClipboard::instance().isCutMode() != sContinuation.clipboard_cut))
    {
        set_result(*response, "stale", "clipboard changed");
        return;
    }
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    const LLSD answer = notification_response_from_arguments(arguments, note);
    if (!answer.isMap() || answer.size() == 0)
    {
        set_result(*response, "rejected", "answer is empty");
        return;
    }
    if (!answer_selects_button(answer, note))
    {
        set_result(*response, "rejected", "answer does not select a prompt button");
        return;
    }
    const std::string stage = sContinuation.stage;
    const uuid_vec_t sources = sContinuation.object_ids;
    const LLUUID folder_id = sContinuation.folder_id;
    const std::set<LLUUID> before_children = sContinuation.before_children;
    const std::string pending_name = sContinuation.arguments["name"].asString();
    const bool accepted = paste_stage
        ? paste_answer_proceeds(answer, note)
        : answer_accepts(answer, note);
    const std::set<LLUUID> before_answer = visible_notification_ids();
    note->respond(answer);
    leapReleasePrompt(note->id());
    sContinuation = Continuation();
    if (accepted)
    {
        LLNotificationPtr next = first_new_notification(before_answer);
        if (next)
        {
            if (!claim_continuation(next, stage, sources, folder_id))
            {
                set_result(*response, "rejected", "inventory prompt is open");
                (*response)["continuation_id"] = sContinuation.continuation_id;
                (*response)["notification_uuid"] = sContinuation.notification_id;
                return;
            }
            fill_awaiting(*response, next);
            return;
        }
    }
    if (paste_stage)
    {
        if (!accepted)
        {
            report_declined(*response, stage);
            return;
        }
        if (folder_id.notNull())
        {
            fill_paste_observation(*response, folder_id, before_children);
            return;
        }
        set_result(*response, "completed_partial");
        (*response)["message"] = PASTE_PARTIAL_MESSAGE;
        return;
    }
    if (stage == "Delete" && !accepted)
    {
        report_declined(*response, stage);
        (*response)["selection"] = ids_as_llsd(sources);
        return;
    }
    if (!accepted)
    {
        report_declined(*response, stage);
        return;
    }
    if (stage == "Rename")
    {
        const LLUUID object_id = sources.empty() ? LLUUID::null : sources.front();
        auto finished = std::make_shared<bool>(false);
        wait_until(response, NAME_WAIT_SECONDS, [object_id, pending_name, finished](Response& reply)
        {
            if (pending_name.empty())
            {
                set_result(reply, "rejected", "name is empty");
                return true;
            }
            LLPanelMainInventory* live_panel = find_main_panel();
            LLInventoryPanel* live = live_panel ? live_panel->getActivePanel() : nullptr;
            LLFolderView* root = live ? live->getRootFolder() : nullptr;
            if (!root || !renamer_visible(root) || view_uuid(root->getRenameItem()) != object_id)
            {
                return false;
            }
            if (!*finished)
            {
                root->setRenameText(pending_name);
                if (root->getRenameText() != pending_name)
                {
                    set_result(reply, "rejected", "editor truncated the name");
                    return true;
                }
                root->finishRenamingItem();
                *finished = true;
            }
            reply["object_id"] = object_id;
            reply["name"] = object_info(object_id)["name"];
            if (reply["name"].asString() == pending_name)
            {
                set_result(reply, "completed");
                return true;
            }
            return false;
        }, [object_id, pending_name, finished](Response& reply)
        {
            reply["object_id"] = object_id;
            reply["name"] = object_info(object_id)["name"];
            if (reply["name"].asString() == pending_name)
            {
                set_result(reply, "completed");
                return;
            }
            set_result(reply, *finished ? "dispatched" : "rejected",
                       *finished ? "rename ran and the result is not yet visible" : "not ready");
        });
        return;
    }
    if (stage != "Delete")
    {
        set_result(*response, "completed");
        return;
    }
    (*response)["selection"] = ids_as_llsd(sources);
    if (delete_finished(sources))
    {
        set_result(*response, "completed");
        return;
    }
    set_result(*response, "dispatched", "delete answer ran and the result is not yet visible");
}

static void run_named_menu_write(LLSD const& data,
                                 const std::string& action_id,
                                 const LLUUID& select_id,
                                 const LLSD& arguments,
                                 bool paste_like)
{
    auto response = std::make_shared<LLEventAPI::Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    auto wrote = std::make_shared<bool>(false);
    wait_until(response, UI_WAIT_SECONDS, [data, action_id, select_id, arguments, paste_like, wrote](LLEventAPI::Response& reply)
    {
        if (*wrote)
        {
            return true;
        }
        if (reject_open_continuation(reply))
        {
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            return true;
        }
        if (!require_user_id(reply, select_id, "folder_id"))
        {
            return true;
        }
        uuid_vec_t ids;
        if (select_id.notNull())
        {
            ids.push_back(select_id);
        }
        std::string reason;
        if (!prepare_rows_for_menu(active, ids, select_id.notNull(), reason))
        {
            if (waitable_row_reason(reason))
            {
                return false;
            }
            set_result(reply, "rejected", reason);
            return true;
        }
        if (!ensure_context_menu(panel, active, reason))
        {
            if (waitable_row_reason(reason))
            {
                return false;
            }
            set_result(reply, reason == "selection changed" ? "stale" : "rejected", reason);
            return true;
        }
        const std::set<LLUUID> before_notes = visible_notification_ids();
        const std::set<LLUUID> before_children = select_id.notNull() ? folder_child_ids(select_id) : std::set<LLUUID>();
        const uuid_vec_t selection = selected_ids(active);
        PromptExpect expect("inventory");
        if (!commit_named_action(panel, action_id, reason))
        {
            set_result(reply, "rejected", reason);
            if (reason == "menu item is disabled")
            {
                report_menu_actions(reply);
            }
            close_open_menu();
            return true;
        }
        *wrote = true;
        if (maybe_answer_prompt(reply, before_notes, arguments, action_id, selection, select_id))
        {
            return true;
        }
        if (paste_like)
        {
            fill_paste_observation(reply, select_id, before_children);
            return true;
        }
        set_result(reply, "completed");
        reply["selection"] = ids_as_llsd(selected_ids(active));
        reply["clipboard"] = clipboard_state();
        return true;
    }, [wrote](LLEventAPI::Response& reply)
    {
        if (*wrote)
        {
            set_result(reply, "dispatched", "write ran and the result is not yet visible");
            return;
        }
        set_result(reply, "rejected", "not ready");
    });
}

void LLInventoryListener::renameObject(LLSD const &data)
{
    ResponsePtr response = std::make_shared<Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    const LLUUID object_id(data["object_id"].asUUID());
    const std::string name = data["name"].asString();
    struct RenameJob
    {
        bool rename_committed = false;
        bool finished = false;
    };
    auto job = std::make_shared<RenameJob>();
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    wait_until(response, NAME_WAIT_SECONDS, [object_id, name, job, arguments](Response& reply)
    {
        std::string reason;
        if (!valid_rename(name, reason))
        {
            set_result(reply, "rejected", reason);
            return true;
        }
        auto report_rename_stop = [&](const char* status, const std::string& reason)
        {
            reply["object_id"] = object_id;
            reply["name"] = object_info(object_id)["name"];
            if (job->rename_committed)
            {
                set_result(reply, "dispatched", "rename ran and the result is not yet visible");
                return;
            }
            set_result(reply, status, reason);
        };
        if (reject_open_continuation(reply))
        {
            if (job->rename_committed)
            {
                report_rename_stop("dispatched", "");
            }
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            if (job->rename_committed)
            {
                report_rename_stop("dispatched", "");
            }
            return true;
        }
        if (!require_user_id(reply, object_id, "object_id"))
        {
            if (job->rename_committed)
            {
                report_rename_stop("dispatched", "");
            }
            return true;
        }
        LLFolderView* root = active->getRootFolder();
        if (renamer_visible(root))
        {
            const LLUUID editor_id = view_uuid(root->getRenameItem());
            if (editor_id.isNull())
            {
                return false;
            }
            if (editor_id != object_id)
            {
                report_rename_stop("rejected", "rename editor is bound to a different object");
                reply["editor_id"] = editor_id;
                return true;
            }
        }
        if (!job->rename_committed)
        {
            uuid_vec_t ids{ object_id };
            if (!(root->getRenameItem() && view_uuid(root->getRenameItem()) == object_id))
            {
                if (!prepare_rows_for_menu(active, ids, true, reason))
                {
                    if (waitable_row_reason(reason))
                    {
                        return false;
                    }
                    set_result(reply, "rejected", reason);
                    return true;
                }
                if (!ensure_context_menu(panel, active, reason))
                {
                    if (waitable_row_reason(reason))
                    {
                        return false;
                    }
                    set_result(reply, "rejected", reason);
                    return true;
                }
                const std::set<LLUUID> before_notes = visible_notification_ids();
                PromptExpect expect("inventory");
                if (!commit_named_action(panel, "Rename", reason))
                {
                    if (waitable_row_reason(reason))
                    {
                        return false;
                    }
                    set_result(reply, "rejected", reason);
                    if (reason == "menu item is disabled")
                    {
                        report_menu_actions(reply);
                    }
                    close_open_menu();
                    return true;
                }
                if (maybe_answer_prompt(reply, before_notes, arguments, "Rename", ids, LLUUID::null))
                {
                    if (sContinuation.continuation_id.notNull())
                    {
                        sContinuation.arguments = LLSD().with("name", name);
                    }
                    return true;
                }
            }
            job->rename_committed = true;
        }
        if (!job->finished && (!renamer_visible(root) || view_uuid(root->getRenameItem()) != object_id))
        {
            return false;
        }
        if (!job->finished)
        {
            if (view_uuid(root->getRenameItem()) != object_id)
            {
                report_rename_stop("rejected", "rename editor is bound to a different object");
                reply["editor_id"] = view_uuid(root->getRenameItem());
                return true;
            }
            root->setRenameText(name);
            if (root->getRenameText() != name)
            {
                report_rename_stop("rejected", "editor truncated the name");
                return true;
            }
            root->finishRenamingItem();
            job->finished = true;
        }
        LLSD info = object_info(object_id);
        reply["object_id"] = object_id;
        reply["name"] = info["name"];
        if (info["name"].asString() == name)
        {
            set_result(reply, "completed");
            return true;
        }
        return false;
    }, [job, object_id, name](Response& reply)
    {
        reply["object_id"] = object_id;
        reply["name"] = object_info(object_id)["name"];
        if (reply["name"].asString() == name)
        {
            set_result(reply, "completed");
            return;
        }
        if (job->finished || job->rename_committed)
        {
            set_result(reply, "dispatched", "rename ran and the result is not yet visible");
            return;
        }
        set_result(reply, "rejected", "not ready");
    });
}

void LLInventoryListener::createFolder(LLSD const &data)
{
    ResponsePtr response = std::make_shared<Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    const std::string name = data["name"].asString();
    const LLUUID folder_id = data.has("folder_id") ? data["folder_id"].asUUID() : LLUUID::null;
    struct CreateJob
    {
        bool created = false;
        bool finished = false;
        LLUUID created_id;
        std::set<LLUUID> before_children;
    };
    auto job = std::make_shared<CreateJob>();
    wait_until(response, NAME_WAIT_SECONDS, [name, folder_id, job](Response& reply)
    {
        std::string reason;
        if (!valid_rename(name, reason))
        {
            set_result(reply, "rejected", reason);
            return true;
        }
        auto report_create_stop = [&]()
        {
            const LLUUID dest = folder_id.notNull() ? folder_id : gInventory.getRootFolderID();
            reply["folder_id"] = dest;
            if (job->created_id.notNull())
            {
                reply["created_id"] = job->created_id;
                reply["name"] = object_info(job->created_id)["name"];
            }
            reply["next_step"] = "rename";
            set_result(reply, "dispatched", "create ran and the result is not yet visible");
        };
        if (reject_open_continuation(reply))
        {
            if (job->created)
            {
                report_create_stop();
            }
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            if (job->created)
            {
                report_create_stop();
            }
            return true;
        }
        if (folder_id.notNull() && !require_user_id(reply, folder_id, "folder_id"))
        {
            if (job->created)
            {
                report_create_stop();
            }
            return true;
        }
        if (!job->created)
        {
            close_open_menu();
            if (folder_id.notNull())
            {
                uuid_vec_t ids{ folder_id };
                if (!prepare_rows_for_menu(active, ids, true, reason))
                {
                    if (waitable_row_reason(reason))
                    {
                        return false;
                    }
                    set_result(reply, "rejected", reason);
                    return true;
                }
                if (!open_context_menu_now(panel, active, reason))
                {
                    if (waitable_row_reason(reason))
                    {
                        return false;
                    }
                    set_result(reply, "rejected", reason);
                    return true;
                }
            }
            else if (!open_add_menu_now(panel, reason))
            {
                set_result(reply, "rejected", reason);
                return true;
            }
            const LLUUID dest = folder_id.notNull() ? folder_id : gInventory.getRootFolderID();
            job->before_children = folder_child_ids(dest);
            if (!commit_named_action(panel, "New Folder", reason))
            {
                set_result(reply, "rejected", reason);
                if (reason == "menu item is disabled")
                {
                    report_menu_actions(reply);
                }
                close_open_menu();
                return true;
            }
            job->created = true;
        }
        const LLUUID dest = folder_id.notNull() ? folder_id : gInventory.getRootFolderID();
        if (job->created_id.isNull())
        {
            job->created_id = find_new_child_folder(folder_id, job->before_children);
        }
        if (job->created_id.isNull())
        {
            report_create_stop();
            return true;
        }
        const LLUUID created = job->created_id;
        reply["created_id"] = created;
        LLFolderView* root = active->getRootFolder();
        if (renamer_visible(root))
        {
            const LLUUID editor_id = view_uuid(root->getRenameItem());
            if (editor_id != created)
            {
                if (!close_unchanged_renamer(root))
                {
                    return false;
                }
            }
        }
        uuid_vec_t ids{ created };
        if (!prepare_rows_for_menu(active, ids, true, reason))
        {
            if (waitable_row_reason(reason))
            {
                return false;
            }
            set_result(reply, "dispatched", reason);
            reply["name"] = object_info(created)["name"];
            reply["next_step"] = "rename";
            return true;
        }
        if (!job->finished)
        {
            if (!renamer_visible(root) || view_uuid(root->getRenameItem()) != created)
            {
                root->startRenamingSelectedItem();
                return false;
            }
            if (view_uuid(root->getRenameItem()) != created)
            {
                report_create_stop();
                reply["editor_id"] = view_uuid(root->getRenameItem());
                reply["folder_id"] = dest;
                return true;
            }
            root->setRenameText(name);
            root->finishRenamingItem();
            job->finished = true;
        }
        LLSD info = object_info(created);
        reply["name"] = info["name"];
        if (info["name"].asString() == name)
        {
            set_result(reply, "completed");
            return true;
        }
        return false;
    }, [job, name, folder_id](Response& reply)
    {
        if (job->created)
        {
            const LLUUID dest = folder_id.notNull() ? folder_id : gInventory.getRootFolderID();
            reply["folder_id"] = dest;
            if (job->created_id.notNull())
            {
                reply["created_id"] = job->created_id;
                reply["name"] = object_info(job->created_id)["name"];
                if (reply["name"].asString() == name)
                {
                    set_result(reply, "completed");
                    return;
                }
            }
            reply["next_step"] = "rename";
            set_result(reply, "dispatched", "create ran and the result is not yet visible");
            return;
        }
        set_result(reply, "rejected", "not ready");
    });
}

void LLInventoryListener::deleteSelection(LLSD const &data)
{
    ResponsePtr response = std::make_shared<Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    auto committed = std::make_shared<bool>(false);
    auto sources = std::make_shared<uuid_vec_t>();
    wait_until(response, UI_WAIT_SECONDS, [arguments, committed, sources](Response& reply)
    {
        if (*committed)
        {
            return true;
        }
        if (reject_open_continuation(reply))
        {
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            close_open_menu();
            return true;
        }
        if (sources->empty())
        {
            *sources = selected_ids(active);
            if (sources->empty())
            {
                close_open_menu();
                set_result(reply, "rejected", "no selection");
                return true;
            }
            if (!require_user_selection(reply, *sources))
            {
                close_open_menu();
                return true;
            }
        }
        else if (selected_ids(active) != *sources)
        {
            close_open_menu();
            set_result(reply, "stale", "selection changed");
            return true;
        }
        std::string reason;
        if (!prepare_rows_for_menu(active, *sources, false, reason))
        {
            if (waitable_row_reason(reason))
            {
                return false;
            }
            close_open_menu();
            set_result(reply, "rejected", reason);
            return true;
        }
        if (!ensure_context_menu(panel, active, reason))
        {
            if (waitable_row_reason(reason))
            {
                return false;
            }
            close_open_menu();
            set_result(reply, reason == "selection changed" ? "stale" : "rejected", reason);
            return true;
        }
        std::set<LLUUID> before_notes = visible_notification_ids();
        PromptExpect expect("inventory");
        if (!commit_named_action(panel, "Delete", reason))
        {
            if (reason == "menu item is disabled")
            {
                report_menu_actions(reply);
                close_open_menu();
                set_result(reply, "rejected", "Delete is disabled");
                return true;
            }
            close_open_menu();
            set_result(reply, "rejected", reason);
            return true;
        }
        *committed = true;
        LLNotificationPtr note = first_new_notification(before_notes);
        if (note)
        {
            if (!claim_continuation(note, "Delete", *sources, LLUUID::null))
            {
                set_result(reply, "rejected", "inventory prompt is open");
                reply["continuation_id"] = sContinuation.continuation_id;
                reply["notification_uuid"] = sContinuation.notification_id;
                return true;
            }
            if (arguments.isDefined() && arguments.isMap() && arguments.size() > 0)
            {
                const LLSD answer = notification_response_from_arguments(arguments, note);
                if (!answer_selects_button(answer, note))
                {
                    fill_awaiting(reply, note);
                    return true;
                }
                const bool accepted = answer_accepts(answer, note);
                const std::set<LLUUID> before_answer = visible_notification_ids();
                note->respond(answer);
                leapReleasePrompt(note->id());
                sContinuation = Continuation();
                if (!accepted)
                {
                    set_result(reply, "completed", "delete cancelled");
                    reply["selection"] = ids_as_llsd(*sources);
                    return true;
                }
                LLNotificationPtr next = first_new_notification(before_answer);
                if (next)
                {
                    if (!claim_continuation(next, "Delete", *sources, LLUUID::null))
                    {
                        set_result(reply, "rejected", "inventory prompt is open");
                        reply["continuation_id"] = sContinuation.continuation_id;
                        reply["notification_uuid"] = sContinuation.notification_id;
                        return true;
                    }
                    fill_awaiting(reply, next);
                    return true;
                }
            }
            else
            {
                fill_awaiting(reply, note);
                return true;
            }
        }
        reply["selection"] = ids_as_llsd(*sources);
        if (delete_finished(*sources))
        {
            set_result(reply, "completed");
            reply["selection"] = ids_as_llsd(selected_ids(active));
            return true;
        }
        set_result(reply, "dispatched", "delete ran and the result is not yet visible");
        return true;
    }, [committed](Response& reply)
    {
        if (*committed)
        {
            set_result(reply, "dispatched", "delete ran and the result is not yet visible");
            return;
        }
        set_result(reply, "rejected", "not ready");
    });
}

static void run_clipboard_write(LLSD const& data, const char* action_id, bool cut)
{
    ResponsePtr response = std::make_shared<LLEventAPI::Response>(LLSD(), data);
    if (leapRejectIfDisconnected(*response))
    {
        return;
    }
    auto wrote = std::make_shared<bool>(false);
    auto bound = std::make_shared<uuid_vec_t>();
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    wait_until(response, UI_WAIT_SECONDS, [action_id, cut, wrote, bound, arguments](LLEventAPI::Response& reply)
    {
        if (*wrote)
        {
            return true;
        }
        if (reject_open_continuation(reply))
        {
            return true;
        }
        LLPanelMainInventory* panel = nullptr;
        LLInventoryPanel* active = nullptr;
        if (!require_default_list(reply, panel, active))
        {
            return true;
        }
        const uuid_vec_t current = selected_ids(active);
        if (bound->empty())
        {
            if (current.empty())
            {
                set_result(reply, "rejected", "no selection");
                return true;
            }
            if (!require_user_selection(reply, current))
            {
                return true;
            }
            *bound = current;
        }
        else if (current != *bound)
        {
            set_result(reply, "stale", "selection changed");
            return true;
        }
        const uuid_vec_t sources = *bound;
        std::string reason;
        if (!prepare_rows_for_menu(active, sources, false, reason))
        {
            if (waitable_row_reason(reason))
            {
                return false;
            }
            set_result(reply, "rejected", reason);
            return true;
        }
        LLSD cut_actions = LLSD::emptyArray();
        const std::set<LLUUID> before_notes = visible_notification_ids();
        PromptExpect expect("inventory");
        const bool committed = cut
            ? commit_cut_once(panel, active, reason, cut_actions)
            : (ensure_context_menu(panel, active, reason) && commit_named_action(panel, action_id, reason));
        if (!committed)
        {
            if (waitable_row_reason(reason))
            {
                return false;
            }
            set_result(reply, reason == "selection changed" ? "stale" : "rejected", reason);
            if (reason == "Cut is disabled")
            {
                reply["actions"] = cut_actions;
            }
            else if (reason == "menu item is disabled")
            {
                report_menu_actions(reply);
                close_open_menu();
            }
            return true;
        }
        *wrote = true;
        if (cut && first_new_notification(before_notes))
        {
            if (maybe_answer_prompt(reply, before_notes, arguments, "Cut", sources, LLUUID::null))
            {
                return true;
            }
            if (!clipboard_holds(sources, true))
            {
                set_result(reply, "completed", "cut cancelled");
                return true;
            }
        }
        if (!clipboard_holds(sources, cut))
        {
            set_result(reply, "rejected", cut ? "clipboard does not hold the cut selection"
                                              : "clipboard does not hold the copied selection");
            return true;
        }
        set_result(reply, "completed");
        reply["clipboard"] = clipboard_state();
        return true;
    }, [wrote](LLEventAPI::Response& reply)
    {
        if (*wrote)
        {
            set_result(reply, "dispatched", "write ran and the result is not yet visible");
            return;
        }
        set_result(reply, "rejected", "not ready");
    });
}

void LLInventoryListener::copySelection(LLSD const &data)
{
    run_clipboard_write(data, "Copy", false);
}

void LLInventoryListener::cutSelection(LLSD const &data)
{
    run_clipboard_write(data, "Cut", true);
}

void LLInventoryListener::pasteInto(LLSD const &data)
{
    const LLUUID folder_id(data["folder_id"].asUUID());
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    run_named_menu_write(data, "Paste", folder_id, arguments, true);
}

void LLInventoryListener::pasteLinkInto(LLSD const &data)
{
    const LLUUID folder_id(data["folder_id"].asUUID());
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    run_named_menu_write(data, "Paste As Link", folder_id, arguments, true);
}

void LLInventoryListener::protectFolder(LLSD const &data)
{
    const LLUUID folder_id(data["folder_id"].asUUID());
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    run_named_menu_write(data, "ProtectFolder", folder_id, arguments, false);
}

void LLInventoryListener::unprotectFolder(LLSD const &data)
{
    const LLUUID folder_id(data["folder_id"].asUUID());
    const LLSD arguments = data.has("arguments") ? data["arguments"] : LLSD();
    run_named_menu_write(data, "UnprotectFolder", folder_id, arguments, false);
}

void LLInventoryListener::getPermissions(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    const LLUUID object_id(data["object_id"].asUUID());
    if (!require_user_id(response, object_id, "object_id"))
    {
        return;
    }
    if (LLViewerInventoryCategory* cat = gInventory.getCategory(object_id))
    {
        set_result(response, "completed");
        response["object_id"] = object_id;
        response["kind"] = "folder";
        response["protected"] = gInventory.getProtectedCategories().count(object_id) > 0;
        response["preferred_type"] = LLFolderType::lookup(cat->getPreferredType());
        return;
    }
    LLViewerInventoryItem* item = gInventory.getItem(object_id);
    if (!item)
    {
        set_result(response, "incomplete", "item is still loading");
        response["message"] = INCOMPLETE_LIST_MESSAGE;
        return;
    }
    const LLPermissions& perms = item->getPermissions();
    set_result(response, "completed");
    response["object_id"] = object_id;
    response["kind"] = item->getIsLinkType() ? "link" : "item";
    response["owner"] = perms.getOwner();
    response["group"] = perms.getGroup();
    response["mask_owner"] = static_cast<S32>(perms.getMaskOwner());
    response["mask_group"] = static_cast<S32>(perms.getMaskGroup());
    response["mask_everyone"] = static_cast<S32>(perms.getMaskEveryone());
    response["mask_next_owner"] = static_cast<S32>(perms.getMaskNextOwner());
    response["modify"] = perms.allowModifyBy(gAgent.getID());
    response["copy"] = perms.allowCopyBy(gAgent.getID());
    response["transfer"] = perms.allowTransferTo(gAgent.getID());
}

void LLInventoryListener::resolveLink(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    const LLUUID object_id(data["object_id"].asUUID());
    if (!require_user_id(response, object_id, "object_id"))
    {
        return;
    }

    LLUUID current_id = object_id;
    LLSD chain = LLSD::emptyArray();
    for (U32 depth = 0; depth <= MAX_LINK_DEPTH; ++depth)
    {
        LLViewerInventoryItem* item = gInventory.getItem(current_id);
        LLViewerInventoryCategory* cat = item ? nullptr : gInventory.getCategory(current_id);
        if (!item && !cat)
        {
            set_result(response, "incomplete", "link target is unloaded");
            response["message"] = INCOMPLETE_LIST_MESSAGE;
            response["status"] = "unresolved";
            response["chain"] = chain;
            return;
        }
        chain.append(current_id);
        const bool is_link = item ? item->getIsLinkType() : cat->getIsLinkType();
        if (!is_link)
        {
            if (is_library_id(current_id) || !in_user_inventory(current_id))
            {
                set_result(response, "unsupported", "resolved target is out of user Inventory scope");
                response["target_id"] = current_id;
                response["chain"] = chain;
                return;
            }
            set_result(response, "completed");
            response["status"] = "resolved";
            response["kind"] = item ? "item" : "folder";
            response["target_id"] = current_id;
            response["chain"] = chain;
            return;
        }
        if (depth == MAX_LINK_DEPTH)
        {
            set_result(response, "rejected", "link depth exceeded");
            response["status"] = "link_depth_exceeded";
            response["chain"] = chain;
            return;
        }
        current_id = item ? item->getLinkedUUID() : cat->getLinkedUUID();
        if (current_id.isNull())
        {
            set_result(response, "rejected", "broken link");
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

void LLInventoryListener::getLinkReplaceState(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    std::string reason;
    LLFloaterLinkReplace* floater = find_link_replace(reason);
    if (!floater)
    {
        set_result(response, "rejected", reason);
        return;
    }
    fill_link_replace_state(response, floater);
    set_result(response, "completed");
}

void LLInventoryListener::setLinkReplaceSource(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    std::string reason;
    LLFloaterLinkReplace* floater = find_link_replace(reason);
    if (!floater)
    {
        set_result(response, "rejected", reason);
        return;
    }
    const LLUUID item_id(data["item_id"].asUUID());
    if (!require_user_item(response, item_id))
    {
        return;
    }
    if (!floater->assignItem(true, item_id, reason))
    {
        set_result(response, "rejected", reason);
        return;
    }
    fill_link_replace_state(response, floater);
    set_result(response, "completed");
}

void LLInventoryListener::setLinkReplaceTarget(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    std::string reason;
    LLFloaterLinkReplace* floater = find_link_replace(reason);
    if (!floater)
    {
        set_result(response, "rejected", reason);
        return;
    }
    const LLUUID item_id(data["item_id"].asUUID());
    if (!require_user_item(response, item_id))
    {
        return;
    }
    if (!floater->assignItem(false, item_id, reason))
    {
        set_result(response, "rejected", reason);
        return;
    }
    fill_link_replace_state(response, floater);
    set_result(response, "completed");
}

void LLInventoryListener::setLinkReplaceDeleteOnly(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    if (!data.has("enabled") || !data["enabled"].isBoolean())
    {
        set_result(response, "rejected", "enabled is missing");
        return;
    }
    std::string reason;
    LLFloaterLinkReplace* floater = find_link_replace(reason);
    if (!floater)
    {
        set_result(response, "rejected", reason);
        return;
    }
    if (!floater->setDeleteOnly(data["enabled"].asBoolean(), reason))
    {
        set_result(response, "rejected", reason);
        return;
    }
    fill_link_replace_state(response, floater);
    set_result(response, "completed");
}

void LLInventoryListener::refreshLinkReplace(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    std::string reason;
    LLFloaterLinkReplace* floater = find_link_replace(reason);
    if (!floater)
    {
        set_result(response, "rejected", reason);
        return;
    }
    if (!floater->refreshCount(reason))
    {
        set_result(response, "rejected", reason);
        return;
    }
    fill_link_replace_state(response, floater);
    set_result(response, "completed");
}

void LLInventoryListener::startLinkReplace(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    std::string reason;
    LLFloaterLinkReplace* floater = find_link_replace(reason);
    if (!floater)
    {
        set_result(response, "rejected", reason);
        return;
    }
    const std::set<LLUUID> before = visible_notification_ids();
    PromptExpect expect("inventory");
    if (!floater->startReplace(reason))
    {
        set_result(response, "rejected", reason);
        fill_link_replace_state(response, floater);
        return;
    }
    LLNotificationPtr note = first_new_notification(before);
    if (note && note->getName() == "ConfirmReplaceLink")
    {
        if (!claim_continuation(note, "Replace Links", uuid_vec_t(), LLUUID::null))
        {
            set_result(response, "rejected", "inventory prompt is open");
            response["continuation_id"] = sContinuation.continuation_id;
            response["notification_uuid"] = sContinuation.notification_id;
            return;
        }
        sContinuation.floater = floater->getHandle();
        sContinuation.source_id = floater->snapshotState()["source_id"].asUUID();
        sContinuation.target_id = floater->snapshotState()["target_id"].asUUID();
        sContinuation.delete_only = floater->snapshotState()["delete_only"].asBoolean();
        sContinuation.input_revision = floater->getInputRevision();
        fill_awaiting(response, note);
        fill_link_replace_state(response, floater);
        return;
    }
    fill_link_replace_state(response, floater);
    set_result(response, "dispatched");
}

void LLInventoryListener::stopLinkReplace(LLSD const &data)
{
    Response response(LLSD(), data);
    if (leapRejectIfDisconnected(response))
    {
        return;
    }
    if (reject_open_continuation(response))
    {
        return;
    }
    std::string reason;
    LLFloaterLinkReplace* floater = find_link_replace(reason);
    if (!floater)
    {
        set_result(response, "rejected", reason);
        return;
    }
    if (!floater->stopReplace(reason))
    {
        set_result(response, "rejected", reason);
        fill_link_replace_state(response, floater);
        return;
    }
    fill_link_replace_state(response, floater);
    set_result(response, "completed");
}
