#pragma once
#include "Exchange.h"
#include <vector>
namespace cumulus {
constexpr size_t maxStateBytes=512*1024;
std::vector<uint8_t> encodeState(const Session&,const Exchange&);
std::optional<Session> decodeState(std::span<const uint8_t>,Exchange&);
void releaseSession(const Session&,Exchange&);
}
