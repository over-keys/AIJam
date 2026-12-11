# Gig Performer / SYNCROOM live routing

AI Jam VST3 is an audio effect, not a MIDI instrument. Place it in Global Rackspace so it can persist across instrument/rackspace switches. Use one instance. This routing is a design, not a verified SYNCROOM integration test.

```mermaid
flowchart LR
  A[Local instrument] --> I[AI Input Mixer]
  R[SYNCROOM remote-only outputs] --> I
  I --> J[AI Jam VST3 - Dry 0]
  A --> S[Send Mixer]
  J --> S
  S --> B[SYNCROOM Bridge input]
  A --> M[Monitor Mixer]
  R --> M
  J --> M
  M --> O[Audio Out / headphones]
```

Each connection is stereo L/R. The SYNCROOM multi-out block must provide remote participants only on the remote path (exclude the local monitor). Leave duplicate bridge monitor outputs disconnected in this direct-monitor configuration. The SYNCROOM bridge receives only the local instrument and AI, never the remote returns. The AI receives humans only, not its own output. Test with AI stopped first and confirm that remote participants do not hear an echo of themselves. Ensure CueMix hardware direct monitoring does not duplicate the host's monitor mix.

Use 44.1 kHz or 48 kHz with your usual buffer size. Increase the buffer if audio drops out, and keep AI Jam's Dry level at 0. Stop via the plugin's own Stop button or mute its downstream output; host-level bypass can route dry human audio into the send path. Set levels conservatively and use headphones. Remote network latency and distributed musical alignment must be assessed in an actual session.
