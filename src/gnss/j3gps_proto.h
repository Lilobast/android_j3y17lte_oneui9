// messages between j3gnss (64-bit AIDL service) and gpsfwd (32-bit, loads Samsung's gps.default.so) over the abstract socket "j3gnss".
// One message per packet (SOCK_SEQPACKET). Same layout for 32 and 64 bit: fixed types, explicit padding.
#pragma once
#include <stdint.h>
#define J3GPS_SOCK "j3gnss"
#define J3GPS_VERSION 1
#define AID_GPS_ 1021
enum { // service -> forwarder
    M_START = 1, M_STOP, M_TIME, M_LOCATION, M_DELETE, M_MODE,
    // forwarder -> service
    M_HELLO = 100, M_CAPS, M_STATUS, M_FIX, M_SV, M_NMEA, M_TIMEREQ, M_WAKE, M_SYSINFO };
struct j3_time { int64_t time, ref; int32_t unc, pad; };
struct j3_pos { double lat, lon; float acc; int32_t pad; };
struct j3_mode { uint32_t mode, recur, interval, acc, ttff, pad; };
struct j3_fix { double lat, lon, alt; int64_t time; float speed, bearing, acc; uint32_t flags; };
struct j3_sv { int32_t svid, constellation; float cn0, elev, azim; uint32_t flags; };
struct j3_svs { int32_t n, pad; struct j3_sv sv[64]; };
struct j3_nmea { int64_t time; int32_t len, pad; char s[1024]; };
struct j3_msg { uint32_t type; int32_t arg; union { struct j3_time time; struct j3_pos pos; struct j3_mode mode; struct j3_fix fix; struct j3_svs svs; struct j3_nmea nmea; }; };
_Static_assert(sizeof(struct j3_fix) == 48 && sizeof(struct j3_svs) == 8 + 64 * 24 && sizeof(struct j3_msg) == 8 + 8 + 64 * 24, "layout");
