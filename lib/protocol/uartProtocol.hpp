#pragma once

#include <stdint.h>
#include "string.h"

namespace protocol
{
inline constexpr uint8_t k_version = 0x01;
inline constexpr uint8_t k_startByte = 0xAA;
inline constexpr uint8_t k_indexVersion = 1;
inline constexpr uint8_t k_indexSrcApp = 2;
inline constexpr uint8_t k_indexType = 3;
inline constexpr uint8_t k_indexSequence = 4;
inline constexpr uint8_t k_indexCommandId = 5;
inline constexpr uint8_t k_indexPayloadLen = 7;  // byte that carries N
inline constexpr uint8_t k_headerSize = 8;         // bytes 0-7
inline constexpr uint8_t k_legacyPayloadSize = 10; // 5×uint16 params
inline constexpr uint8_t k_maxNowPlayingLen = 60;
inline constexpr uint8_t k_maxLibraryNameLen = 55;
inline constexpr uint8_t k_maxLibraryAlbumLen = 40;
// MD5 hex digest length, used as the moOde thmcache lookup key (see notifyLibraryEntry).
inline constexpr uint8_t k_maxLibraryArtHashLen = 32;
inline constexpr uint16_t k_browseUp = 0xFFFE;
inline constexpr uint16_t k_browseRoot = 0xFFFF;
inline constexpr uint8_t k_libraryEntryFolder = 0;
inline constexpr uint8_t k_libraryEntryTrack = 1;
inline constexpr uint8_t k_libraryEntryEmpty = 2;
inline constexpr uint8_t k_libraryEntryRadio = 3;
// entryType/idx/total(5) + nameLen(1) + name(<=55) + albumLen(1) + album(<=40) +
// hashLen(1) + hash(<=32), i.e. the MSG_LIBRARY_ENTRY layout — the largest payload type.
inline constexpr uint8_t k_libraryEntryMaxPayloadSize =
    5 + 1 + k_maxLibraryNameLen + 1 + k_maxLibraryAlbumLen + 1 + k_maxLibraryArtHashLen;
inline constexpr uint8_t k_maxPayloadSize = k_libraryEntryMaxPayloadSize;
// header(8) + max-payload + checksum(1)
inline constexpr uint8_t k_maxPacketSize = k_headerSize + k_maxPayloadSize + 1;
// header(8) + legacy-params(10) + checksum(1)
inline constexpr uint8_t k_commandPacketSize = k_headerSize + k_legacyPayloadSize + 1;
// k_maxPayloadSize/k_maxPacketSize are uint8_t — a silent wraparound here would corrupt
// every packet's length byte, so fail the build instead of shipping that.
static_assert(k_libraryEntryMaxPayloadSize <= 255, "library-entry payload exceeds uint8_t range");
static_assert(static_cast<int>(k_headerSize) + k_maxPayloadSize + 1 <= 255,
              "k_maxPacketSize would overflow uint8_t");
// The BLE notify path (BleNotifications.cpp::notifyLibraryEntry) sends the library-entry fields
// (without the UART header) as one GATT notification. CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU=256
// in sdkconfig caps the usable ATT payload at 256-3=253 bytes regardless of what the Android
// side requests via requestMtu() — this assert stops a future field addition from silently
// exceeding that ceiling (ble_hs_mbuf_from_flat() would just drop the notification, not crash,
// but the feature would silently stop working).
static_assert(k_libraryEntryMaxPayloadSize <= 253, "library-entry payload exceeds BLE ATT MTU headroom");
} // namespace protocol

#define UART_PROTOCOL_VERSION protocol::k_version
#define UART_START_BYTE protocol::k_startByte

#define PROTO_INDEX_VERSION protocol::k_indexVersion
#define PROTO_INDEX_SRC_APP protocol::k_indexSrcApp
#define PROTO_INDEX_TYPE protocol::k_indexType
#define PROTO_INDEX_SEQUENCE protocol::k_indexSequence
#define PROTO_INDEX_COMMAND_ID protocol::k_indexCommandId
#define PROTO_INDEX_PARAMS protocol::k_indexParams
#define PROTO_INDEX_CHECKSUM protocol::k_indexChecksum

enum MessageType : uint8_t
{
    MSG_COMMAND        = 0x01,
    MSG_STATUS         = 0x02,
    MSG_ACK            = 0x03,
    MSG_NACK           = 0x04,
    MSG_NOW_PLAYING    = 0x05,
    // payload: elapsed_s(u16 LE) + duration_s(u16 LE) + is_playing(u8)
    MSG_TRACK_PROGRESS = 0x06,
    // payload: entryType(u8) + index(u16 LE) + total(u16 LE) + nameLen(u8) + name(nameLen bytes)
    // + albumLen(u8) + album(albumLen bytes, empty for browse/playlist listings)
    // + hashLen(u8) + hash(hashLen bytes: 0 or 32 ascii-hex MD5 chars, search results only)
    MSG_LIBRARY_ENTRY  = 0x07,
    // ESP32->RPi only; payload = playlist name (UTF-8, no terminator). commandId
    // selects which playlist action (see CMD_PLAYLIST_* below).
    MSG_PLAYLIST_CMD   = 0x08,
    // RPi->ESP32 only; payload = ok(u8, 0/1) + result message (UTF-8, no terminator).
    // Reports the outcome of a CMD_PLAYLIST_SAVE/_SAVE_OVERWRITE/_LOAD/_DELETE request.
    MSG_PLAYLIST_RESULT = 0x09,
};

#define UART_PACKET_SIZE protocol::k_maxPacketSize

enum CommandId : uint16_t
{
    CMD_NO_ACTION = 0x000,
    CMD_SYS_POWER = 0x0001,
    CMD_SYS_RPI_SHUTDOWN = 0x0002,
    CMD_SYS_HEARTBEAT = 0x0003,
    CMD_SYS_NOHEARTBEAT = 0x0004,
    CMD_NEXT_TRACK = 0x0100,
    CMD_PREVIOUS_TRACK = 0x0101,
    CMD_PLAY_PAUSE = 0x0102,
    CMD_STOP_TRACK = 0x0103,
    CMD_SKIP_FORWARD = 0x0104,
    CMD_SKIP_BACK = 0x0105,
    CMD_PREV_MENU_ITEM = 0x0106,
    CMD_NEXT_MENU_ITEM = 0x0107,
    CMD_ITEM_SELECT = 0x0108,
    CMD_EXIT_ITEM = 0x0109,
    CMD_DISPLAY_OFF = 0x010B,
    CMD_TOGGLE_METER_ON = 0x010C,
    CMD_TOGGLE_METER_OFF = 0x010D,
    CMD_DISPLAY_ON = 0x010E,
    CMD_TOGGLE_DAC_ON = 0x010A,
    CMD_TOGGLE_DAC_OFF = 0x010F,
    CMD_ROTARY_LEFT = 0x0110,
    CMD_ROTARY_RIGHT = 0x0111,
    CMD_ROTARY_ACTION = 0x0112,
    CMD_TOGGLE_DAC = 0x0113,
    CMD_TOGGLE_DISPLAY = 0x0114,
    CMD_TOGGLE_METER = 0x0115,
    CMD_CYCLE_BRIGHTNESS = 0x0116,
    CMD_COVER_VIEW_ON = 0x0117,
    CMD_COVER_VIEW_OFF = 0x0118,
    CMD_TOGGLE_COVER_VIEW = 0x0119,
    CMD_REPEAT_ON = 0x011A,
    CMD_REPEAT_OFF = 0x011B,
    CMD_TOGGLE_REPEAT = 0x011C,
    CMD_RANDOM_ON = 0x011D,
    CMD_RANDOM_OFF = 0x011E,
    CMD_TOGGLE_RANDOM = 0x011F,
    CMD_SET_BRIGHTNESS_UP = 0x0120,
    CMD_SET_BRIGHTNESS_DOWN = 0x0121,
    CMD_SELECT_PANEL_PLAYBACK = 0x0122,
    CMD_SELECT_PANEL_RADIO    = 0x0123,
    CMD_SELECT_PANEL_PLAYLIST = 0x0124,
    CMD_SELECT_PANEL_FOLDER   = 0x0125,
    CMD_SELECT_PANEL_TAG      = 0x0126,
    CMD_SELECT_PANEL_ALBUM    = 0x0127,
    // param0 = child index, or protocol::k_browseUp / protocol::k_browseRoot
    CMD_BROWSE_REQUEST        = 0x0128,
    // param0 = index of file in current listing; appends to the MPD queue
    CMD_ADD_TRACK             = 0x0129,
    // returns the current MPD queue through MSG_LIBRARY_ENTRY packets
    CMD_PLAYLIST_REQUEST      = 0x012A,
    // param0 = zero-based position in the current MPD queue; starts playback
    CMD_PLAY_TRACK            = 0x012B,
    // param0 = zero-based position in the current MPD queue; removes it from the queue
    CMD_REMOVE_TRACK          = 0x012C,
    // param0 = folder index in the current library listing; appends up to 50 contained tracks
    CMD_ADD_FOLDER             = 0x012D,
    // param0 = folder index in the current library listing; replaces the queue with up to 50 tracks
    CMD_REPLACE_WITH_FOLDER    = 0x012E,
    // returns saved playlist names through MSG_LIBRARY_ENTRY packets (sent via LIBRARY_CMD_CHAR, param unused)
    CMD_PLAYLIST_LIST_REQUEST  = 0x012F,
    // MSG_PLAYLIST_CMD payload = new playlist name
    CMD_PLAYLIST_SAVE            = 0x0130,
    // MSG_PLAYLIST_CMD payload = playlist name to overwrite (rm then save)
    CMD_PLAYLIST_SAVE_OVERWRITE  = 0x0131,
    // MSG_PLAYLIST_CMD payload = playlist name to load
    CMD_PLAYLIST_LOAD            = 0x0132,
    // MSG_PLAYLIST_CMD payload = playlist name to delete
    CMD_PLAYLIST_DELETE          = 0x0133,
    CMD_CLEAR_QUEUE               = 0x0134,
    // MSG_PLAYLIST_CMD payload = search text; results stream back via MSG_LIBRARY_ENTRY
    CMD_LIBRARY_SEARCH_ARTIST     = 0x0135,
    CMD_LIBRARY_SEARCH_ALBUM      = 0x0136,
    CMD_LIBRARY_SEARCH_ANY        = 0x0137,
    // param0 = index into the last search result listing; appends to the MPD queue
    CMD_ADD_SEARCH_RESULT          = 0x0138,
    // param0 = target position as a percent (0-100) of the current track's duration
    CMD_SEEK_TO_PERCENT             = 0x0139,
    // param0 = current queue position, param1 = destination queue position
    CMD_MOVE_TRACK                  = 0x013A
};

enum PowerCommand : uint8_t
{
    POWER_ACTIVE = 0x01,
    POWER_SLEEP = 0x02,
    POWER_DEEP_SLEEP = 0x03
};

enum AppId : uint8_t
{
    APP_ESP32 = 0x01,
    APP_PI = 0x02
};

struct UartMessage
{
    uint8_t  startByte;
    uint8_t  version;
    uint8_t  srcApp;
    uint8_t  msgType;
    uint8_t  sequence;
    uint16_t commandId;
    // Outgoing commands: set params[], leave payloadLen = 0 (serialize fills it).
    // Incoming MSG_NOW_PLAYING: read nowPlayingText / nowPlayingLen.
    uint16_t params[5];
    uint8_t  nowPlayingText[protocol::k_maxNowPlayingLen + 1];
    uint8_t  nowPlayingLen;
    // Incoming MSG_TRACK_PROGRESS: elapsed/duration in seconds and playback state.
    uint16_t trackElapsedSec;
    uint16_t trackDurationSec;
    bool     trackIsPlaying;
    // Incoming MSG_LIBRARY_ENTRY: 0=folder, 1=track, 2=empty-listing sentinel.
    uint8_t  libraryEntryType;
    uint16_t libraryEntryIndex;
    uint16_t libraryEntryTotal;
    uint8_t  libraryEntryName[protocol::k_maxLibraryNameLen + 1];
    uint8_t  libraryEntryNameLen;
    // Album name for search-result entries; empty for browse/playlist listings.
    uint8_t  libraryEntryAlbum[protocol::k_maxLibraryAlbumLen + 1];
    uint8_t  libraryEntryAlbumLen;
    // MD5 hex digest of the album's directory path, used to fetch moOde's cached thumbnail;
    // empty for browse/playlist listings (thumbnail lookup is search-results-only).
    uint8_t  libraryEntryArtHash[protocol::k_maxLibraryArtHashLen + 1];
    uint8_t  libraryEntryArtHashLen;
    // Outgoing MSG_PLAYLIST_CMD: playlist name payload (ESP32->RPi).
    uint8_t  playlistNameOut[protocol::k_maxLibraryNameLen + 1];
    uint8_t  playlistNameOutLen;
    // Incoming MSG_PLAYLIST_RESULT: outcome of a save/load/delete request.
    bool     playlistResultOk;
    uint8_t  playlistResultMessage[protocol::k_maxLibraryNameLen + 1];
    uint8_t  playlistResultMessageLen;
    uint8_t  checksum;

    UartMessage()
        : startByte(UART_START_BYTE), version(UART_PROTOCOL_VERSION), srcApp(APP_ESP32),
          msgType(MSG_COMMAND), sequence(0), commandId(0), nowPlayingLen(0),
          trackElapsedSec(0), trackDurationSec(0), trackIsPlaying(false),
          libraryEntryType(0), libraryEntryIndex(0), libraryEntryTotal(0),
          libraryEntryNameLen(0), libraryEntryAlbumLen(0), libraryEntryArtHashLen(0), playlistNameOutLen(0),
          playlistResultOk(false), playlistResultMessageLen(0), checksum(0)
    {
        memset(params, 0, sizeof(params));
        memset(nowPlayingText, 0, sizeof(nowPlayingText));
        memset(libraryEntryName, 0, sizeof(libraryEntryName));
        memset(libraryEntryAlbum, 0, sizeof(libraryEntryAlbum));
        memset(libraryEntryArtHash, 0, sizeof(libraryEntryArtHash));
        memset(playlistNameOut, 0, sizeof(playlistNameOut));
        memset(playlistResultMessage, 0, sizeof(playlistResultMessage));
    }
};

uint8_t calculateChecksum(const uint8_t *p_data);
// Returns the total packet size written into p_buffer.
uint8_t serializeMessage(UartMessage &rMsg, uint8_t *p_buffer);
bool deserializeMessage(const uint8_t *p_buffer, UartMessage &rMsg);
