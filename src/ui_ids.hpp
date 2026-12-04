/*
 * RadioPS5 - widget identifiers and icon glyph codes shared by the UI files.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

namespace rps
{

enum WidgetId : int
{
    ID_NONE = 0,
    ID_START = 99,
    ID_TASK_BASE = 100, // + page

    ID_R_CAT = 200,
    ID_R_LIST,
    ID_R_SEARCH,
    ID_R_SEARCHBTN,
    ID_R_PLAY,
    ID_R_STOP,
    ID_R_PREV,
    ID_R_NEXT,
    ID_R_FAV,
    ID_R_VOLDN,
    ID_R_VOLUP,
    ID_R_GENRES,
    ID_R_CATBTN = 230, // +category
    ID_R_SEND = 240,
    ID_R_BG = 241,

    ID_FM_DIAL = 300,
    ID_FM_SEEKDN,
    ID_FM_SEEKUP,
    ID_FM_STATIC,
    ID_FM_POWER,
    ID_FM_PRESET = 310, // +0..5

    ID_V_MODE = 400, // +mode
    ID_V_FULL = 410,
    ID_W_LIST = 420,

    ID_M_QUERY = 500,
    ID_M_SEARCH,
    ID_M_LIST,
    ID_M_CLEAR,

    ID_L_USER = 550,
    ID_L_PASS,
    ID_L_SERVER,
    ID_L_GO,

    ID_LIB_FILES = 600,
    ID_LIB_XFERS,
    ID_LIB_RESCAN,

    ID_C_ROOMS = 700,
    ID_C_USERS,
    ID_C_INPUT,
    ID_C_SEND,
    ID_C_REFRESH,
    ID_C_ROOMFIELD,
    ID_C_JOIN,
    ID_C_AUDIBLE = 720, // +0..9

    ID_S_THEME = 800, // +theme
    ID_S_DAYNIGHT = 820,
    ID_S_VIS,
    ID_S_FMSTATIC,
    ID_S_MP3,
    ID_S_COUNTRY,
    ID_S_CLOCK,
    ID_S_SLSK_USER,
    ID_S_SLSK_PASS,
    ID_S_SLSK_SERVER,
    ID_S_SLSK_GO,
    ID_S_SLSK_AUTO,
    ID_S_SCREENOFF,
    ID_S_BG_ALWAYS,
    ID_S_BG_NOTIFY,
    ID_S_BG_HANDOFF,
    ID_S_BG_STOP,
};

enum Glyph : int
{
    G_PLAY = 0,
    G_PAUSE,
    G_STOP,
    G_PREV,
    G_NEXT,
    G_STAR,
    G_STAR_EMPTY,
    G_VOL,
    G_SEARCH,
    G_RADIO,
    G_DIAL,
    G_VIS,
    G_MUSIC,
    G_FOLDER,
    G_CHAT,
    G_GEAR,
    G_HEART,
    G_USER,
    G_DOWN,
    G_NOTE,
    G_GLOBE,
    G_POWER,
};

} // namespace rps
