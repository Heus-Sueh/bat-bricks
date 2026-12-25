#include "port/config/port_options.hpp"
#include "port/memory/nu_arena.hpp"
#include "port/vfs/vfs.hpp"

#include <android/log.h>
#include <jni.h>
#include <string>

namespace {
constexpr const char *kLogTag = "BatBricks";
}

extern "C" JNIEXPORT jboolean JNICALL Java_org_batbricks_app_BatBricksActivity_nativeInitializeCore(
    JNIEnv *env, jobject /*thiz*/, jstring j_game_dir, jstring j_save_dir) {
  if (j_game_dir == nullptr || j_save_dir == nullptr) {
    return JNI_FALSE;
  }
  const char *game_cstr = env->GetStringUTFChars(j_game_dir, nullptr);
  const char *save_cstr = env->GetStringUTFChars(j_save_dir, nullptr);
  const std::string game_dir(game_cstr ? game_cstr : "");
  const std::string save_dir(save_cstr ? save_cstr : "");
  env->ReleaseStringUTFChars(j_game_dir, game_cstr);
  env->ReleaseStringUTFChars(j_save_dir, save_cstr);

  if (!batbricks::memory::NuArena::Global().Initialize()) {
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Failed to initialize NuArena4G on arm64-v8a");
    return JNI_FALSE;
  }

  batbricks::vfs::VirtualFileSystem vfs;
  if (!vfs.Mount(game_dir, save_dir)) {
    __android_log_print(ANDROID_LOG_WARN, kLogTag, "Failed to mount game directory: %s", game_dir.c_str());
    return JNI_FALSE;
  }

  const auto opts = batbricks::config::PortOptions::LoadFromFile(std::filesystem::path(save_dir) / "bat-bricks.cfg");
  __android_log_print(ANDROID_LOG_INFO, kLogTag,
                      "bat-bricks arm64-v8a initialized (%zu files indexed, strict_parity=%d)",
                      vfs.IndexedFileCount(), opts.IsStrictParityMode() ? 1 : 0);
  return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL Java_org_batbricks_app_BatBricksActivity_nativeShutdownCore(JNIEnv * /*env*/,
                                                                                              jobject /*thiz*/) {
  batbricks::memory::NuArena::Global().Shutdown();
  __android_log_print(ANDROID_LOG_INFO, kLogTag, "bat-bricks core shut down cleanly");
}
