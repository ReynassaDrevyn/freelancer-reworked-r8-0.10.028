#include "OverlayModel.h"
#include <cmath>
#include <sstream>
namespace dev {
Command ParseCommand(const std::string &text) {
  std::istringstream input(text);
  std::string word, extra;
  input >> word;
  Command result;
  if(word=="pa"){
    using analyzer::Action;std::string action;input>>action;auto& q=result.analyzerRequest;
    auto fail=[&](){result.kind=CommandKind::Invalid;result.error="Use pa start [overview|focused] | stop | export | arm [ms] | bookmark text | scene text | settings text | key 0/6..9";return result;};
    result.kind=CommandKind::Performance;
    if(action=="start"){
      std::string mode;if(!(input>>mode))mode="overview";
      if(mode!="overview" && mode!="focused")return fail();
      q.action=static_cast<unsigned>(mode=="focused"?Action::Focused:Action::Overview);q.seconds=mode=="focused"?30:0;
    }else if(action=="stop")q.action=static_cast<unsigned>(Action::Stop);
    else if(action=="export")q.action=static_cast<unsigned>(Action::Export);
    else if(action=="arm"){
      q.action=static_cast<unsigned>(Action::Arm);q.value=50;std::string threshold;
      if(input>>threshold){char* end=nullptr;auto value=strtoul(threshold.c_str(),&end,10);if(!end || *end || value<1 || value>10000)return fail();q.value=value;}
    }else if(action=="scene" || action=="settings" || action=="bookmark"){
      q.action=static_cast<unsigned>(action=="scene"?Action::Scene:action=="settings"?Action::Settings:Action::Bookmark);
      std::string text;std::getline(input>>std::ws,text);if(text.empty() || text.size()>=sizeof(q.text))return fail();strcpy_s(q.text,text.c_str());return result;
    }else if(action=="key"){
      int key;if(!(input>>key) || (key!=0 && (key<6 || key>9)))return fail();result.kind=CommandKind::PerformanceKey;result.value=float(key);
    }else return fail();
    if(input>>extra)return fail();return result;
  }
  if (word == "help")
    result.kind = CommandKind::Help;
  else if (word == "quit")
    result.kind = CommandKind::Quit;
  else if (word == "screenshot")
    result.kind = CommandKind::Screenshot;
  else if (word == "timescale") {
    if (!(input >> result.value) || !std::isfinite(result.value) ||
        result.value < .1f || result.value > 4.f) {
      result.error = "Use timescale 0.1..4 (1 restores normal speed).";
      return result;
    }
    result.kind = CommandKind::Timescale;
  }
  if (result.kind == CommandKind::Invalid || (input >> extra)) {
    result.kind = CommandKind::Invalid;
    result.error = "Unknown command or extra arguments. Type help.";
  }
  return result;
}
bool CaptureMessage(bool open, UINT message, WPARAM key, LPARAM flags) {
  if (!open)
    return false;
  if ((message == WM_SYSKEYDOWN || message == WM_SYSKEYUP) &&
      (key == VK_TAB || key == VK_F4))
    return false;
  if (message == WM_ACTIVATE || message == WM_ACTIVATEAPP ||
      message == WM_KILLFOCUS)
    return false;
  return (message >= WM_KEYFIRST && message <= WM_KEYLAST) ||
         (message >= WM_MOUSEFIRST && message <= WM_MOUSELAST) ||
         message == WM_INPUT;
}
} // namespace dev
