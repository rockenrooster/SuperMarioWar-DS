// DS port: every path is inside the data pack.
#include "path.h"

#include <array>
#include <cassert>
#include <cctype>

namespace fs = std::filesystem;


bool FileExists(const std::string& path)
{
    return fs::exists(path);
}

std::string convertPath(const std::string& source)
{
    return source;
}

std::string convertPath(std::string_view relpath, const std::filesystem::path& packdir)
{
    constexpr std::array<std::string_view, 2> prefixes {
        "gfx/packs/",
        "sfx/packs/",
    };
    for (std::string_view prefix : prefixes) {
        if (!relpath.starts_with(prefix))
            continue;

        relpath.remove_prefix(prefix.length());

        //If the file exists, return the path to it
        fs::path path = packdir / relpath;
        if (fs::exists(path))
            return path.generic_string();

        //If not, use the classic file
        return convertPath(std::string(prefix) + "Classic/" + std::string(relpath));
    }
    return convertPath(std::string(relpath));
}

// Takes a path to a file and gives you back the file name (with or without author) as a char *
std::string GetNameFromFileName(const std::string& path, bool stripAuthor)
{
    constexpr char PATH_SEPARATOR = '/';

    size_t left_pos = 0;
    size_t right_pos = path.length();

    const size_t sep_pos = path.find_last_of(PATH_SEPARATOR);
    if (sep_pos != std::string::npos)
        left_pos = sep_pos + 1;

    if (stripAuthor) {
        const size_t underscore_pos = path.find_first_of('_', left_pos);
        if (underscore_pos != std::string::npos)
            left_pos = underscore_pos + 1;
    }

    const size_t dot_pos = path.find_last_of('.', right_pos);
    if (dot_pos != std::string::npos && left_pos < dot_pos)
        right_pos = dot_pos;

    assert(right_pos >= left_pos);
    return path.substr(left_pos, right_pos - left_pos);
}

//Takes a file name and gives you back just the name of the file with no author or file extention
//and the first letter of the name will come back capitalized
std::string stripCreatorAndExt(const std::string& filename)
{
    size_t firstUnderscore = filename.find("_");    //find first _
    if (firstUnderscore == std::string::npos)   //if not found start with first character
        firstUnderscore = 0;
    else
        firstUnderscore++;                      //we don't want the _

    std::string withoutPrefix = filename.substr(firstUnderscore);   //substring without bla_ and .map (length-4)
    withoutPrefix = withoutPrefix.substr(0, withoutPrefix.length() - 4);        //i have no idea why this doesn't work if i do it like this: (leaves .map if the map starts with an underscore)

    //Capitalize the first letter so the hash table sorting works correctly
    if (!withoutPrefix.empty())
        withoutPrefix[0] = static_cast<char>(::toupper(withoutPrefix[0]));

    return withoutPrefix;
}

//Takes a path to a file and gives you back just the name of the file with no author or file extention
std::string stripPathAndExtension(const std::string& path)
{
    size_t chopHere = path.find("_");   //find first _
    if (chopHere == std::string::npos) {    //if not found, then find the beginning of the filename
        chopHere = path.find_last_of(dirSeparator());  //find last /
        if (chopHere == std::string::npos)  //if not found, start with first character
            chopHere = 0;
        else
            chopHere++;                     //we don't want the /
    } else {
        chopHere++;                     //we don't want the _
    }

    std::string withoutPath = path.substr(chopHere);    //substring without bla_
    withoutPath = withoutPath.substr(0, withoutPath.length() - 4); //and without extension like .map (length-4)

    return withoutPath;
}
