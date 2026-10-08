// Standalone search checks: compile with C++20 and /utf-8 (MSVC).
#include "../src/CommandSearch.h"
#include <cassert>
#include <iostream>

int main()
{
    using CommandSearch::Score;
    assert(Score("", "Export movie", "", "") == 0);
    assert(Score("  \t ", "Export movie", "", "") == 0);
    assert(Score("EXPORT", "Export movie", "", "") >= 0);
    assert(Score("xprt", "Export movie", "", "") >= 0);
    assert(Score("  export   prores  ", "Export movie", "", "prores h264") >= 0);
    assert(Score("prores export", "Export movie", "", "prores h264") >= 0);
    assert(Score("export banana", "Export movie", "", "prores") == -1);
    assert(Score("zxqj", "Export movie", "", "") == -1);
    assert(Score("intensita", "Intensità", "", "") == Score("INTENSITÀ", "Intensità", "", ""));
    assert(CommandSearch::Fold("ÀÈÉÌÒÙ") == "aeeiou");
    assert(Score("export", "Esporta filmato", "", "export movie") >= 0);
    assert(Score("v002", "shot.1001.exr", "D:\\renders\\v002\\shot.1001.exr", "") >= 0);
    assert(Score("diffuse", "diffuse", "EXR layer", "") > Score("diffuse", "diffuse.indirect", "EXR layer", ""));
    assert(Score("export", "Export movie", "", "") > Score("export", "Settings", "", "export"));
    assert(Score("exr diffuse", "diffuse", "EXR layer", "") >= 0);
    assert(Score("diffuse z", "diffuse", "EXR layer", "") == -1);
    assert(CommandSearch::Fold(std::string("\xc3", 1)) == std::string("\xc3", 1));
    std::cout << "17 command search checks passed\n";
}
