// rollup entry for ext/trystero/index.js — three of Trystero's signaling strategies over one shared core:
//   ws-relay  our own relays (thurn + taxis) or any ws-relay you run — the default
//   nostr     public Nostr relays (Trystero's built-in list)
//   torrent   public WebTorrent trackers (Trystero's built-in list)
// Both ends of a room must use the SAME strategy (and, for ws-relay, the same URLs): a pairing link carries it.
// No accounts needed by any of them; firebase / supabase (need your project) and mqtt (a large client) are not here.
export { joinRoom as joinRelayRoom, getRelaySockets, setRelayConnectivity } from '@trystero-p2p/ws-relay';
export { joinRoom as joinNostrRoom } from '@trystero-p2p/nostr';
export { joinRoom as joinTorrentRoom } from '@trystero-p2p/torrent';

export const GCU_RELAYS = Object.freeze([
  'wss://thurn.gentropic.org/relay',
  'wss://taxis.gentropic.org/relay',
]);
