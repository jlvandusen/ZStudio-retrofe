/* This file is part of RetroFE (ArcadeMaster fork). GPL-3.0, see LICENSE.txt.
 *
 * ArcadeMaster (docs/14 item 5): a folder listing kept between runs.
 *
 * Opening a big list for the first time after a start read thousands of directory entries on the main thread: every
 * ROM folder of the list (CollectionInfoBuilder::ImportRomDirectory) and every art folder its pictures come from
 * (Utils::populateCache). On a busy hard disk that was most of a 2.8 s freeze.
 *
 * This cache keeps each folder's names on disk (on C:, under %LOCALAPPDATA%), keyed on the folder's last-write time.
 * NTFS and ReFS move a folder's last-write time whenever an entry in it is created, deleted or renamed, so an equal
 * time means an equal listing; then one open of the folder replaces reading all of its entries. Folders on any other
 * file system (FAT, exFAT, network shares) are always read from disk and never stored.
 *
 * At start a low-priority thread loads the file and checks every stored folder once (one open each). A folder checked
 * in this run is not checked again: RetroFE's own file cache never re-reads a folder during a run either.
 */
#pragma once

#include <memory>
#include <string>
#include <vector>

class DirListCache
{
public:
    struct Entry {
        std::string name;    // as on disk (case kept)
        bool isFile = false; // regular file, or a link to one
        bool isDir = false;  // directory, or a link / junction to one
    };
    using Listing = std::shared_ptr<const std::vector<Entry>>;

    // Load the stored listings for this frontend root and start the background check. Call once, early.
    static void start(const std::string& frontendRoot);
    // The entries of `dir` (files and folders, no "." / ".."). Returns false when it is not a readable folder.
    static bool list(const std::string& dir, Listing& out);
    // Write the file now if anything changed (at exit).
    static void flush();
    static bool enabled();
};
