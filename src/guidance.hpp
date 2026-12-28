// SPDX-License-Identifier: MPL-2.0
/* The next turn of a route in iDrive's own maps, read from copies of what
 * iDrive tells the instrument cluster (capability `tap`: TCP 30502 on vlan73,
 * SOME/IP service b006, as on the Supra and G-series cars). Nothing is sent.
 * Only the native form of this application gets those copies: a module's
 * start() is false. No drawing; road names stay out of the log. */
#ifndef SUPRA_DASH_GUIDANCE_HPP
#define SUPRA_DASH_GUIDANCE_HPP

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

#include "nbt/app/tap.hpp"

namespace supra {

/* How the arrow bends. The right-hand one follows its left-hand one. */
enum Bend {
  kNoBend, kStraight, kSlightLeft, kSlightRight, kSharpLeft, kSharpRight, kLeftTurn, kRightTurn,
  kUTurnLeft, kUTurnRight, kArrive, kRoundabout
};
Bend bend_of(int cluster_code);

struct Turn {
  bool ok;  // iDrive guides
  Bend bend;
  char distance[10];  // to the turn, as iDrive writes it for the cluster; "" unknown
  const char* unit;   // of `distance`, "" unknown
  char road[24];      // ASCII; "" unknown
  float km_left;      // to the destination; 0 unknown
};

/* Puts the cluster's messages together. Not thread safe. */
class TurnReader {
 public:
  TurnReader();
  /* One TCP segment as captured, its Ethernet header first. */
  void frame(const uint8_t* data, size_t size);
  void read(Turn* out) const;
  unsigned messages() const { return messages_; }  // of the guidance service

 private:
  enum { kStreams = 3, kRoom = 8192, kSlots = 12 };
  struct Stream {
    uint16_t port;  // iDrive's end; 0: free
    uint32_t next;  // the sequence number that follows
    size_t used;
    unsigned age;
    uint8_t data[kRoom];
  };
  // What the cluster's models say, by their ids.
  struct Road { uint32_t id; char text[24]; };
  struct Name { uint32_t id, road; };
  struct Way { uint32_t id; char text[10]; uint8_t unit; };
  struct Step { uint32_t id, name, way; uint8_t code; };
  void take(Stream* stream);
  void message(const uint8_t* body, size_t size);
  void forget();
  template <class T> static T* slot(T* all, uint32_t id, unsigned* turn);
  template <class T> static const T* find(const T* all, uint32_t id);

  Stream streams_[kStreams];
  Road roads_[kSlots];
  Name names_[kSlots];
  Way ways_[kSlots];
  Step steps_[kSlots];
  unsigned turns_[4];  // the slot to give away next, of each kind
  uint32_t first_, current_;  // steps
  bool active_;
  float km_;
  unsigned ages_, messages_;
};

/* A TurnReader on Tap's thread. */
class Guidance {
 public:
  Guidance();
  ~Guidance();
  bool start();  // true while copies may come
  bool started() const { return started_; }
  void read(Turn* out);
  unsigned messages();

 private:
  Guidance(const Guidance&);
  Guidance& operator=(const Guidance&);
  static void on_state(unsigned rule, bool on, void* user);
  static void on_frame(unsigned rule, const uint8_t* data, size_t size, void* user);
#ifndef REDLINE_NO_TAP  // set for every file of a module
  nbt::app::Tap tap_;
#endif
  pthread_mutex_t lock_;
  TurnReader reader_;
  bool started_;
};

void demo_turn(uint64_t now_ms, bool metric, Turn* out);

}  // namespace supra

#endif  // SUPRA_DASH_GUIDANCE_HPP
