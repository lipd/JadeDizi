#pragma once
#include "Controls.h"
inline constexpr double kJadeWidth = 948, kJadeHeight = 609;
struct JadePanelHost {
    virtual ~JadePanelHost() = default;
    virtual float get(int index) = 0;
    virtual float controller(int index) = 0;
    virtual void set(int index, float value) = 0;
    virtual void gesture(int index, bool begin) = 0;
    virtual void midi(int status, int data1, int data2) = 0;
    virtual int note() = 0;
    virtual int art() = 0;
    virtual float meter() = 0;
    virtual float finger() = 0;
    virtual float flow() = 0;
    virtual jade::Playing performance() = 0;
    virtual jade::PlayingDetail detail() = 0;
};
