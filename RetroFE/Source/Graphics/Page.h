/* This file is part of RetroFE.
 *
 * RetroFE is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * RetroFE is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with RetroFE.  If not, see <http://www.gnu.org/licenses/>.
 */
#pragma once

#include "../Collection/CollectionInfo.h"

#include <functional>
#include <map>
#include <string>
#include <list>
#include <vector>

class Component;
class Configuration;
class ScrollingList;
class Text;
class Item;
class Sound;

class Page
{

public:

    enum ScrollDirection
    {
        ScrollDirectionForward,
        ScrollDirectionBack,
        ScrollDirectionIdle,
        ScrollDirectionPlaylistForward,
        ScrollDirectionPlaylistBack,
    };

    Page(Configuration &c, int layoutWidth, int layoutHeight );
    virtual ~Page();
    void deInitialize();
    virtual void onNewItemSelected();
    virtual void onNewScrollItemSelected();
    void returnToRememberSelectedItem();
    void rememberSelectedItem();
    std::map<std::string, size_t> getLastPlaylistOffsets() const;
    void setLastPlaylistOffsets(const std::map<std::string, size_t>& offsets);
    CollectionInfo* detachCollection();
    void highlightLoadArt();
    bool pushCollection(CollectionInfo *collection);
    bool popCollection();
    void enterMenu();
    void exitMenu();
    void enterGame();
    void trackChange();
    void exitGame();
    const std::string& getPlaylistName() const;
    void favPlaylist();
    void nextPlaylist();
    void prevPlaylist();
    void selectPlaylist(const std::string& playlist);
    void nextCyclePlaylist(const std::vector<std::string>& list);
    void prevCyclePlaylist(const std::vector<std::string>& list);
    void pushMenu(ScrollingList *s, int index = -1);
    void updatePlaylistMenuPosition();
    bool isMenusFull() const;
    void setLoadSound(Sound *chunk);
    void setUnloadSound(Sound *chunk);
    void setHighlightSound(Sound *chunk);
    void setSelectSound(Sound *chunk);
    Item *getSelectedMenuItem();
    // ArcadeMaster: the game the per-game pictures (controls card, backdrop ...) were last loaded for. The main loop
    // compares it with the list's real selection: attract mode and other moves that do not go through the highlight
    // steps left the card of an earlier game on screen (RACE1, 2026-11-27).
    Item *artItem() const { return artItem_; }
    ScrollingList* getAnActiveMenu();
    bool addComponent(Component *c);
    void pageScroll(ScrollDirection direction);
    void letterScroll(ScrollDirection direction);
    void metaScroll(ScrollDirection direction, std::string attribute);
    void cfwLetterSubScroll(ScrollDirection direction);
    size_t getCollectionSize();
    size_t getSelectedIndex();
    void selectRandom();
    bool selectItemByName(const std::string& name, const std::string& collection);   // ArcadeMaster: cabinet link
    void selectRandomPlaylist(CollectionInfo* collection, std::vector<std::string> cycleVector);
    void start();
    void stop();
    void setCurrentLayout(int layout);
    int getCurrentLayout() const;
    // ArcadeMaster: the touchAction of the topmost visible touch button on `monitor` under (x, y) in that monitor's
    // layout pixels, or "" - its onTouch animation is played
    std::string touchActionAt(int monitor, float x, float y);
    // ArcadeMaster (touch the list): the active list's item under (x, y) as an offset from the selected item
    bool touchListAt(int monitor, float x, float y, int& offset);
    // ArcadeMaster: move the selection by `offset` items at once (a jump, like selectRandom)
    void selectByOffset(int offset);
    // ArcadeMaster: breadcrumbs (reloadableText type="am_breadcrumb") - this page's collections, outermost first, and
    // the whole path across RetroFE's page stack (set by RetroFE; "MAIN > RACING > ALL GAMES")
    std::vector<std::string> collectionPath();
    static std::function<std::string()> breadcrumbProvider;
    // ArcadeMaster: a list's name as people should read it. Lists ArcadeMaster generates carry machine names - a
    // TeknoParrot install's list is "AM_TP_ArcadeMaster_frontend_CORE_am_emulators_Teknoparrot_Subscribed", which the
    // breadcrumb and the playlist title showed as it is (James 2026-11-29). AM_TP_<path> -> the install folder's name
    // ("Teknoparrot Subscribed"), AM_PC -> "PC Games", other underscores -> spaces.
    static std::string friendlyListName(const std::string& name);
    // ArcadeMaster: touch panels - the panel shown on a monitor ("" = the layout has none), and switching it
    std::string currentPanel(int monitor);
    bool showPanel(int monitor, const std::string& panel);
    bool panelVisible(const Component* c);
    int getLayoutWidthByMonitor(int monitor);
    int getLayoutHeightByMonitor(int monitor);
    void setLayoutWidthByMonitor(int monitor, int width);
    void setLayoutHeightByMonitor(int monitor, int height);
    void setScrolling(ScrollDirection direction);
    bool isHorizontalScroll();
    unsigned int getMenuDepth() const;
    Item *getSelectedItem();
    Item *getSelectedItem(int offset);
    void removeSelectedItem();
    void setScrollOffsetIndex(size_t i);
    size_t getScrollOffsetIndex();
    bool isIdle();
    bool isAttractIdle();
    bool isGraphicsIdle();
    bool isMenuIdle();
    void setStatusTextComponent(Text *t);
    void update(float dt);
    void updateReloadables(float dt);
    void cleanup();
    void draw(int monitor);
    void freeGraphicsMemory();
    void allocateGraphicsMemory();
    void pumpGraphicsPreparation();
    // ArcadeMaster (docs/14 item 5): with perfDetail on, the pump times each component and keeps the slowest three
    static bool perfDetail;
    // ArcadeMaster: with perfLog on, update() times each menu and component and keeps the slowest here (hitch lines)
    static bool perfFrame;
    std::string perfUpdateSlowest;
    std::string perfSlowest;
    bool isGraphicsReadyForFirstRender() const;
    void deInitializeFonts( ) const;
    void initializeFonts( ) const;
    void playSelect();
    bool isSelectPlaying();
    void allocateMenuSpritePoints(bool updatePlaylistMenu) const;
    std::string getCollectionName();
    CollectionInfo *getCollection();
    void  setMinShowTime(float value);
    float getMinShowTime() const;
    std::string controlsType() const;
    void setControlsType(const std::string& type);
    void  menuScroll();
    void playlistScroll();
    void  highlightEnter();
    void  highlightExit();
    void  playlistEnter();
    void  playlistExit();
    void playlistNextEnter();
    void playlistNextExit();
    void playlistPrevEnter();
    void playlistPrevExit();
    void triggerEventOnAllMenus(const std::string& event);
    void  menuJumpEnter();
    void  menuJumpExit();
    void  attractEnter( );
    void  attract( );
    void  attractExit( );
    void gameInfoEnter();
    void gameInfoExit();
    void collectionInfoEnter();
    void collectionInfoExit();
    void buildInfoEnter();
    void buildInfoExit();
    void  jukeboxJump( );
    void  triggerEvent( const std::string& action );
    void  setText( const std::string& text, int id );
    void  addPlaylist();
    void  removePlaylist();
    void  togglePlaylist();
    void consumeDirtyPlaylistsForActiveCollection();
    void  reallocateMenuSpritePoints(bool updatePlaylistMenu = true) const;
    bool  isMenuScrolling() const;
    bool  isUserScrollInputActive() const;
    void  setUserScrollInputActive(bool active);
    bool isPlaylistScrolling() const;
    bool isGamesScrolling() const;
    bool hasPlaylistMenu() const { return playlistMenu_ != nullptr; }   // ArcadeMaster: the layout has a playlist menu
    bool  isPlaying() const;
    void  resetScrollPeriod() const;
    void decelerateScrollPeriod(float dt);
    bool canMenuCoast() const;
    bool canBeginMenuCoast() const;
    bool wasUserScrollInputActive_ = false;
    void beginMenuCoast();
    void  updateScrollPeriod() const;
    bool  isMenuFastScrolling() const;
    void  scroll(bool forward, bool playlist);
    ScrollDirection getScrolling() const { return scrolling_; }
    bool  hasSubs();
    int   getLayoutWidth(int layout);
    int   getLayoutHeight(int layout);
    void  setLayoutWidth(int layout, int width);
    void  setLayoutHeight(int layout, int height);
    void  setJukebox();
    bool  isJukebox() const;
    bool  isJukeboxPlaying();
    void  skipForward( );
    void  skipBackward( );
    void  skipForwardp( );
    void  skipBackwardp( );
    void  pause( );
    void resume();
    void  restart( );
    void restartAllByMonitor(int monitor);
    unsigned long long getCurrent( );
    unsigned long long getDuration( );
    bool  isPaused( );
    void setLocked(bool locked);
    bool isLocked() const;
    ScrollingList* getPlaylistMenu();
    void setPlaylistMenu(ScrollingList*);
    void setIsLaunched(bool isLaunched);
    bool getIsLaunched() const;
    bool playlistExists(const std::string&);
    void setSelectedItem();
    bool fromPreviousPlaylist = false;
    bool fromPlaylistNav = false;
    static const int MAX_LAYOUTS = 20; // TODO Put this behind a key 

private:
    void playlistChange();
    std::string lastPlaylistName_;
    std::string collectionName_;
    Configuration &config_;
    std::string controlsType_;
    bool locked_;
    int currentLayout_;

    struct MenuInfo_S
    {
        CollectionInfo* collection;
        CollectionInfo::Playlists_T::iterator playlist;
        bool queueDelete;
    };
    using CollectionVector_T = std::list<MenuInfo_S>;
    
    using MenuVector_T = std::vector<std::vector<ScrollingList *>>;
    void reloadPlaylistFromDisk(const std::string& playlistName, CollectionInfo* collection);
    void reloadPlaylistIfDirty(const std::string& playlistName, CollectionInfo* collection);
    void setActiveMenuItemsFromPlaylist(MenuInfo_S info, ScrollingList* menu);

    std::vector<ScrollingList *> activeMenu_;
    ScrollingList* anActiveMenu_;
    ScrollingList* playlistMenu_;
    ScrollingList* getMasterMenuForScroll(bool playlist) const;
    unsigned int menuDepth_;
    MenuVector_T menus_;
    CollectionVector_T collections_;
    CollectionVector_T deleteCollections_;

    static const unsigned int NUM_LAYERS = 20;
    std::vector<std::vector<Component*>> LayerComponents_; // Grouped by layer
    std::list<ScrollingList *> deleteMenuList_;
    std::list<CollectionInfo *> deleteCollectionList_;
    std::map<std::string, size_t> lastPlaylistOffsets_;

    ScrollDirection scrolling_ = ScrollDirectionIdle;
    bool scrollActive_;
    bool playlistScrollActive_;
    bool gameScrollActive_;
    bool userScrollInputActive_ = false;

    Item *selectedItem_;
    Item *artItem_ = nullptr;
    Text *textStatusComponent_;
    Sound *loadSoundChunk_;
    Sound *unloadSoundChunk_;
    Sound *highlightSoundChunk_;
    Sound *selectSoundChunk_;
    float minShowTime_;
    CollectionInfo::Playlists_T::iterator playlist_;
    std::vector<int> layoutWidth_;
    std::vector<int> layoutHeight_;
    std::vector<int> layoutWidthByMonitor_;
    std::vector<int> layoutHeightByMonitor_;
    std::map<int, std::string> currentPanel_;   // ArcadeMaster: touch panels, per monitor
    bool jukebox_;
    bool isLaunched_ = false;

    bool cachedIsIdle_{ true };
    bool cachedIsMenuIdle_{ true };
    bool cachedIsGraphicsIdle_{ true };
    bool cachedIsAttractIdle_{ true };
	bool pendingScrollSelect_{ false };

    void invalidateIdleCache(); // Helper to flag state as active

};
