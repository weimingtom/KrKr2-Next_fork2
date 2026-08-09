#pragma once

void TVPInitLibAVCodec();

// FFmpeg compatibility - map deprecated functions to new ones
#define av_free_packet(pkt) av_packet_unref(pkt)
