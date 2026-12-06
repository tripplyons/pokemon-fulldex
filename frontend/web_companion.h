// WEB COMPANION (COMPANION, WHILE YOU PLAY): the companion in a web browser on another device on the same
// network (a phone beside the PC or the Switch): your party, bag, place and map, and a battle's match-ups,
// as the companion reads them. A small web server on this device, read-only: it answers the page, its data
// and its pictures and nothing else; the game publishes what it has read (Publish) and the page asks for it
// again every two seconds.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace WebCompanion
{
// Serving on port (local: only this device can open it, for tests). False if the port could not be had.
bool Start(int port = 8765, bool local = false);
void Stop();
bool On();
// The address to open, as "http://192.168.1.20:8765" ("" when off or not on a network).
std::string Address();
// What the page shows: its data (JSON) and its pictures by name (PNG), as the game last read it.
void Publish(const std::string& json, std::map<std::string, std::vector<uint8_t>> files);
// A picture as PNG (pixels 0xAARRGGBB, as the companion keeps them).
std::vector<uint8_t> Png(const std::vector<uint32_t>& argb, int w, int h);
// How many requests it has answered (tests).
unsigned Answered();
}
