// More different cars in traffic (docs/game-internals.md 12m).
#pragma once

class PS2Runtime;

namespace vcs
{
    // The game keeps at most 12 vehicle models loaded, the police's and the scripts' included, and reads another zone car
    // every 350 frames: 6 to 9 models drive around however dense the traffic. With Streaming memory above the PS2's, the
    // models stay (while 3 MB of the heap are free), a new one is read every 1.5 s until the zone's are in, and the spawner
    // prefers those not on the street yet. VCS_TRAFFIC_MODELS=0: the game's. "trafficmodels" in the control channel.
    void installTrafficModelHooks(PS2Runtime &runtime);
}
