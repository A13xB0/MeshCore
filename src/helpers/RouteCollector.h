#pragma once

#include "Packet.h"
#include <string.h>

namespace mesh {

// RouteCollector keeps the routes one flood request reached this node by: the
// first copy's path, then each duplicate's, distinct, up to MaxRoutes.
//
// Flood handling keeps only the first copy of a packet, and the first copy is
// the fastest, not the best: a weak direct link that happens to decode beats a
// strong relayed one. Collecting every route lets the sender measure each and
// choose, rather than inheriting whichever arrived first.
template <int MaxRoutes>
class RouteCollector {
public:
  struct Route {
    uint8_t path_len;              // encoded: hash size in the top two bits, hop count below
    uint8_t path[MAX_PATH_SIZE];   // hop hashes, in the order the request crossed them
  };

  // begin starts collecting for the request whose packet hash is given. A
  // collection already open is replaced.
  void begin(const uint8_t pkt_hash[MAX_HASH_SIZE], unsigned long close_at) {
    memcpy(_hash, pkt_hash, MAX_HASH_SIZE);
    _close_at = close_at;
    _count = 0;
    _active = true;
  }

  bool active() const { return _active; }
  unsigned long closeAt() const { return _close_at; }
  void end() { _active = false; }

  // matches reports whether a packet hash is the request being collected.
  bool matches(const uint8_t pkt_hash[MAX_HASH_SIZE]) const {
    return _active && memcmp(_hash, pkt_hash, MAX_HASH_SIZE) == 0;
  }

  // add records a route. False for an invalid path, one already held, or a
  // full collection.
  bool add(uint8_t path_len, const uint8_t* path) {
    if (!_active || !Packet::isValidPathLen(path_len)) return false;
    const uint8_t bytes = byteLen(path_len);
    for (int i = 0; i < _count; i++) {
      if (_routes[i].path_len == path_len && memcmp(_routes[i].path, path, bytes) == 0) return false;
    }
    if (_count >= MaxRoutes) return false;
    _routes[_count].path_len = path_len;
    memcpy(_routes[_count].path, path, bytes);
    _count++;
    return true;
  }

  int count() const { return _count; }
  const Route& route(int i) const { return _routes[i]; }

  // encode writes the report: [version][count] then, per route, the encoded
  // path_len and its hash bytes. Routes that would not fit are left out and the
  // count says how many were written. Returns the bytes written, 0 if not even
  // the header fits.
  size_t encode(uint8_t* buf, size_t cap) const {
    if (cap < 2) return 0;
    size_t n = 2;
    uint8_t written = 0;
    for (int i = 0; i < _count; i++) {
      const uint8_t bytes = byteLen(_routes[i].path_len);
      if (n + 1 + bytes > cap) break;
      buf[n++] = _routes[i].path_len;
      memcpy(&buf[n], _routes[i].path, bytes);
      n += bytes;
      written++;
    }
    buf[0] = ReportVersion;
    buf[1] = written;
    return n;
  }

  static const uint8_t ReportVersion = 1;

  static uint8_t byteLen(uint8_t path_len) { return (path_len & 63) * ((path_len >> 6) + 1); }

private:
  Route _routes[MaxRoutes];
  uint8_t _hash[MAX_HASH_SIZE];
  unsigned long _close_at = 0;
  int _count = 0;
  bool _active = false;
};

// reversePath writes the same hops in the opposite order: a route a request
// came in by, as the route back. Returns the encoded path_len, unchanged.
inline uint8_t reversePath(uint8_t* dest, const uint8_t* src, uint8_t path_len) {
  const uint8_t size = (path_len >> 6) + 1;
  const uint8_t hops = path_len & 63;
  for (uint8_t h = 0; h < hops; h++) {
    memcpy(&dest[h * size], &src[(hops - 1 - h) * size], size);
  }
  return path_len;
}

// parsePathBody reads [path_len][hash bytes]. A request's plaintext arrives
// zero-padded to the cipher's block, so zeroes after the path are allowed;
// anything else there, a short body or an invalid encoding is rejected.
inline bool parsePathBody(const uint8_t* body, size_t len, uint8_t* path_len, const uint8_t** path) {
  if (body == nullptr || len < 1 || !Packet::isValidPathLen(body[0])) return false;
  const uint8_t bytes = (body[0] & 63) * ((body[0] >> 6) + 1);
  if (len < (size_t)1 + bytes) return false;
  for (size_t i = (size_t)1 + bytes; i < len; i++) {
    if (body[i] != 0) return false;
  }
  *path_len = body[0];
  *path = &body[1];
  return true;
}

}  // namespace mesh
