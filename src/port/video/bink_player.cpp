#include "port/video/bink_player.hpp"

#ifdef BAT_BRICKS_WITH_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}
#endif

namespace batbricks::video {

BinkPlayer::~BinkPlayer() { Close(); }

bool BinkPlayer::Open(const std::filesystem::path &bik_path) {
  Close();
  if (!std::filesystem::exists(bik_path)) {
    last_error_ = "Bink file not found: " + bik_path.string();
    return false;
  }

#ifdef BAT_BRICKS_WITH_FFMPEG
  AVFormatContext *fmt = nullptr;
  if (avformat_open_input(&fmt, bik_path.c_str(), nullptr, nullptr) < 0) {
    last_error_ = "avformat_open_input failed for " + bik_path.string();
    return false;
  }
  if (avformat_find_stream_info(fmt, nullptr) < 0) {
    avformat_close_input(&fmt);
    last_error_ = "avformat_find_stream_info failed";
    return false;
  }

  int v_idx = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (v_idx < 0) {
    avformat_close_input(&fmt);
    last_error_ = "No video stream found in Bink file";
    return false;
  }

  const AVStream *stream = fmt->streams[v_idx];
  const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
  if (codec == nullptr) {
    avformat_close_input(&fmt);
    last_error_ = "FFmpeg decoder not available for stream codec";
    return false;
  }

  AVCodecContext *cctx = avcodec_alloc_context3(codec);
  if (cctx == nullptr || avcodec_parameters_to_context(cctx, stream->codecpar) < 0 ||
      avcodec_open2(cctx, codec, nullptr) < 0) {
    if (cctx != nullptr) {
      avcodec_free_context(&cctx);
    }
    avformat_close_input(&fmt);
    last_error_ = "Failed to open FFmpeg video decoder context";
    return false;
  }

  SwsContext *sws = sws_getContext(cctx->width, cctx->height, cctx->pix_fmt, cctx->width, cctx->height,
                                   AV_PIX_FMT_RGBA, SWS_BILINEAR, nullptr, nullptr, nullptr);
  if (sws == nullptr) {
    avcodec_free_context(&cctx);
    avformat_close_input(&fmt);
    last_error_ = "Failed to create swscale RGBA converter";
    return false;
  }

  fmt_ctx_ = fmt;
  codec_ctx_ = cctx;
  sws_ctx_ = sws;
  video_stream_idx_ = v_idx;
  info_.width = static_cast<uint32_t>(cctx->width);
  info_.height = static_cast<uint32_t>(cctx->height);
  info_.frame_count = stream->nb_frames > 0 ? static_cast<uint32_t>(stream->nb_frames) : 0u;
  info_.fps = av_q2d(stream->avg_frame_rate);
  open_ = true;
  return true;
#else
  last_error_ = "BAT_BRICKS_WITH_FFMPEG is disabled in this build";
  return false;
#endif
}

void BinkPlayer::Close() {
#ifdef BAT_BRICKS_WITH_FFMPEG
  if (sws_ctx_ != nullptr) {
    sws_freeContext(static_cast<SwsContext *>(sws_ctx_));
    sws_ctx_ = nullptr;
  }
  if (codec_ctx_ != nullptr) {
    auto *cctx = static_cast<AVCodecContext *>(codec_ctx_);
    avcodec_free_context(&cctx);
    codec_ctx_ = nullptr;
  }
  if (fmt_ctx_ != nullptr) {
    auto *fmt = static_cast<AVFormatContext *>(fmt_ctx_);
    avformat_close_input(&fmt);
    fmt_ctx_ = nullptr;
  }
#endif
  video_stream_idx_ = -1;
  info_ = {};
  open_ = false;
}

bool BinkPlayer::DecodeNextFrameRGBA(std::vector<uint8_t> &out_rgba) {
#ifdef BAT_BRICKS_WITH_FFMPEG
  if (!open_) {
    return false;
  }
  auto *fmt = static_cast<AVFormatContext *>(fmt_ctx_);
  auto *cctx = static_cast<AVCodecContext *>(codec_ctx_);
  auto *sws = static_cast<SwsContext *>(sws_ctx_);

  AVPacket *pkt = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  bool decoded = false;

  while (av_read_frame(fmt, pkt) >= 0) {
    if (pkt->stream_index == video_stream_idx_) {
      if (avcodec_send_packet(cctx, pkt) >= 0 && avcodec_receive_frame(cctx, frame) == 0) {
        out_rgba.resize(static_cast<size_t>(cctx->width) * static_cast<size_t>(cctx->height) * 4u);
        uint8_t *dst_data[4] = {out_rgba.data(), nullptr, nullptr, nullptr};
        int dst_linesize[4] = {cctx->width * 4, 0, 0, 0};
        sws_scale(sws, frame->data, frame->linesize, 0, cctx->height, dst_data, dst_linesize);
        decoded = true;
        av_packet_unref(pkt);
        break;
      }
    }
    av_packet_unref(pkt);
  }

  av_frame_free(&frame);
  av_packet_free(&pkt);
  return decoded;
#else
  (void)out_rgba;
  return false;
#endif
}

} // namespace batbricks::video
