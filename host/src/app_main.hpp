// Included ahead of every app source built for another system: the real main
// is the host runtime's (main.cpp). An app's main takes (int, char**).
#pragma once

int zandex_app_main(int argc, char** argv);
#define main zandex_app_main
