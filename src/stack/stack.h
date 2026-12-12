// Stack and project files -> World + scripts. Every unknown or invalid thing is an error with a position.
#pragma once
#include "world/world.h"
namespace taro {
struct LinePos { int line, col; };                 // source position of the first character of a script line
struct Script { u32 obj; string file; string text; vector<LinePos> lines; };
struct Asset { u32 obj; string name, src; };        // pictures (obj = stack) and painted layers (obj = card or background)
struct Project { World world; vector<Script> scripts; vector<string> files; vector<Asset> assets; string hash() const; };   // hash: identifies the program; saved images name it
bool project_load(const string& path, Project* p, Diags& d);          // <stack> or <project>
string stack_canonical(const Project& p, u32 stack);                  // canonical stack XML
string dedent(string_view text, vector<int>* removed);                // textwrap.dedent; removed[i] = columns cut from line i
}  // namespace taro
