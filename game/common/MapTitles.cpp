#include "MapTitles.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string.h>

// DS port: the original shows a map by its file name. Words that are written together, and
// names that need more than capitals, are listed here; mapTitle() makes the others readable.
// Only for what is shown: maps are still found and sorted by their file names.
namespace {
struct Title { const char* file; const char* title; };

constexpr Title TITLES[] = {  // sorted; small letters, without the author
    {"0factory", "Zero Factory"},
    {"0smw", "Super Mario War"},
    {"1-3", "World 1-3"},
    {"1986", "1986"},
    {"2skyfight", "Two Sky Fight"},
    {"3blockforts", "Three Block Forts"},
    {"4highabove", "Four High Above"},
    {"5fall", "Five Fall"},
    {"abovethedomes", "Above the Domes"},
    {"airships is healtthy eat dem!", "Airships Is Healthy!"},
    {"aisland", "An Island"},
    {"alecs castle inverted", "Alec's Castle Inverted"},
    {"another storm to remote control", "Another Storm"},
    {"as seen on tv", "As Seen on TV"},
    {"battleblockarea", "Battle Block Area"},
    {"blockfort", "Block Fort"},
    {"boos mansion", "Boo's Mansion"},
    {"bounce2lava", "Bounce to Lava"},
    {"bowsers castle", "Bowser's Castle"},
    {"bowsers castle 2", "Bowser's Castle 2"},
    {"bumpit", "Bump It"},
    {"buster_beetle_s_tower", "Buster Beetle's Tower"},
    {"castle o awesome", "Castle o' Awesome"},
    {"castleout", "Castle Out"},
    {"chainlink", "Chain Link"},
    {"childs play", "Child's Play"},
    {"colorpile", "Color Pile"},
    {"coolnights", "Cool Nights"},
    {"darkrock", "Dark Rock"},
    {"dkjungle", "DK Jungle"},
    {"doomsday", "Doomsday"},
    {"dottedplus", "Dotted Plus"},
    {"double-t", "Double T"},
    {"doubledown", "Double Down"},
    {"doublevision", "Double Vision"},
    {"dxmcastle", "DXM Castle"},
    {"fastlane", "Fast Lane"},
    {"g-guy-s polar base", "G-Guy's Polar Base"},
    {"ghosthouse", "Ghost House"},
    {"ghostship", "Ghost Ship"},
    {"greenhill", "Green Hill"},
    {"hidenseek", "Hide 'n' Seek"},
    {"i guess ill give it a chance", "I'll Give It a Chance"},
    {"icecap", "Ice Cap"},
    {"icecube", "Ice Cube"},
    {"im freezing", "I'm Freezing"},
    {"industialzone", "Industrial Zone"},
    {"islands of questionable support", "Questionable Islands"},
    {"jump n bump", "Jump 'n' Bump"},
    {"lunarbase", "Lunar Base"},
    {"mbc", "MBC"},
    {"mcmishima-s", "McMishima's"},
    {"mrisland1", "Mr Island 1"},
    {"mrisland2", "Mr Island 2"},
    {"mrisland3", "Mr Island 3"},
    {"mrisland4", "Mr Island 4"},
    {"mrisland5", "Mr Island 5"},
    {"mrisland6", "Mr Island 6"},
    {"nightvalley", "Night Valley"},
    {"ninja gaiden 1 - 1-1", "Ninja Gaiden 1-1"},
    {"olympianflora", "Olympian Flora"},
    {"orions belt", "Orion's Belt"},
    {"peach_s_castle", "Peach's Castle"},
    {"pianta village - village", "Pianta Village"},
    {"piemont", "Piemont"},
    {"pipestruck", "Pipe Struck"},
    {"pirates of the mushroom kingdom", "Mushroom Pirates"},
    {"piratescookie", "Pirate's Cookie"},
    {"pirhana playground", "Piranha Playground"},
    {"prepare to joust buzzard bait", "Joust: Buzzard Bait"},
    {"quarterblock", "Quarter Block"},
    {"rainbowride", "Rainbow Ride"},
    {"rainbowroadredux", "Rainbow Road Redux"},
    {"skyhigh", "Sky High"},
    {"smb2", "Super Mario Bros. 2"},
    {"smb3", "Super Mario Bros. 3"},
    {"smb3 1-hammer", "SMB3 1-Hammer"},
    {"smb3 5-1", "SMB3 5-1"},
    {"smb3 5-2", "SMB3 5-2"},
    {"smb3 5-3", "SMB3 5-3"},
    {"smb3 5-4", "SMB3 5-4"},
    {"smb3 5-5", "SMB3 5-5"},
    {"smb3 5-6", "SMB3 5-6"},
    {"smb3 5-7", "SMB3 5-7"},
    {"smb3 5-8", "SMB3 5-8"},
    {"smb3 5-9", "SMB3 5-9"},
    {"smb3 5-airship", "SMB3 5-Airship"},
    {"smb3 5-fortress1", "SMB3 5-Fortress 1"},
    {"smb3 5-fortress2", "SMB3 5-Fortress 2"},
    {"smb3 5-hammer", "SMB3 5-Hammer"},
    {"smb3 5-tower", "SMB3 5-Tower"},
    {"smw", "Super Mario World"},
    {"smworld bonus", "SMW Bonus"},
    {"somemoon", "Some Moon"},
    {"spacemap", "Space Map"},
    {"spacemy", "Space My"},
    {"special_bombboss_minigame", "Bomb Boss"},
    {"special_bonushouse", "Bonus House"},
    {"special_boxes_minigame", "Boxes"},
    {"special_fireboss_minigame", "Fire Boss"},
    {"special_hammerboss_minigame", "Hammer Boss"},
    {"special_pipe_minigame", "Pipe Coins"},
    {"ssbmjunglejapes", "Jungle Japes"},
    {"store for this and that", "This and That Store"},
    {"thecourtyard", "The Courtyard"},
    {"topwar", "Top War"},
    {"treefort", "Tree Fort"},
    {"unnamed castle map", "Unnamed Castle"},
    {"war2", "War 2"},
    {"warios castle", "Wario's Castle"},
    {"warpzone", "Warp Zone"},
    {"what", "What?"},
    {"world1-2", "World 1-2"},
    {"yoshisisland", "Yoshi's Island"},
    {"zelda 1 - 1st quest level 1", "Zelda: Level 1"},
};

bool isSmall(const std::string& word)
{
    static const char* const words[] = {"a", "and", "at", "for", "from", "in", "is", "like", "of", "on", "the", "to", "with"};
    return std::any_of(std::begin(words), std::end(words), [&](const char* small) { return word == small; });
}
} // namespace

std::string mapTitle(const std::string& name)
{
    std::string key = name;
    for (char& c : key)
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    const Title* known = std::lower_bound(std::begin(TITLES), std::end(TITLES), key.c_str(),
        [](const Title& a, const char* b) { return strcmp(a.file, b) < 0; });
    if (known != std::end(TITLES) && key == known->file)
        return known->title;

    std::string title, word;
    const auto finish = [&] {
        if (word.empty())
            return;
        if (title.empty() || !isSmall(word))
            word[0] = static_cast<char>(toupper(static_cast<unsigned char>(word[0])));
        if (!title.empty())
            title += ' ';
        title += word;
        word.clear();
    };
    for (size_t i = 0; i < name.size(); i++) {
        const unsigned char c = name[i];
        if (c == ' ' || c == '_') {
            finish();
            continue;
        }
        if (isupper(c) && !word.empty() && islower(static_cast<unsigned char>(word.back())))
            finish();
        word += name[i];
    }
    finish();
    return title;
}
