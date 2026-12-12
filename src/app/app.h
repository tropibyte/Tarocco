// Command line, event loop and outputs shared by the interpreter and by compiled binaries.
#pragma once
#include "world/world.h"
namespace taro {
struct Sent { bool engine = false; bool error = false; };   // engine: nobody stopped the message; error: a script error ended the event
struct Engine {                                            // implemented once by the interpreter and once by the compiled runtime
  virtual bool start() = 0;                                // run script-level initialisers
  virtual void begin_event() = 0;                          // reset step and memory budgets
  virtual Sent send(u32 target, const string& msg, const vector<InputArg>& args) = 0;
  virtual vector<VarOut> vars() = 0;                       // values as text, complete enough to restore them
  virtual bool restore(const vector<VarOut>& vars, string* err) = 0;
  virtual string program_hash() = 0;
 protected:
  ~Engine() {}
};
struct AppOptions { string input, trace, state, frames, state_dir, load, save, images, record; int scale = 1; bool quiet = false, live = false, save_each = false, dated = false; };
// One image file: program hash, world state, script values, checksum.
string image_save(World& w, Engine& e);
bool image_load(string_view data, World& w, Engine& e, string* err);
string event_xml(const InputEvent& e);
int app_main(int argc, char** argv, World& w, Engine& e);
void run_events(World& w, Engine& e, const vector<InputEvent>& ev, const AppOptions& o, int* failures);
string error_lines(const string& type, const string& msg, const string& file, int line, const string& func);
}  // namespace taro
