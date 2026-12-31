cmake_minimum_required(VERSION 3.22)
project(np2android C CXX)

# __FILE__ に、ビルドした PC のフォルダのパスが入らないようにする (公開する APK に残るため)。
# app/src/main/cpp からの相対パスになる。デバッグ情報のパスは変えない (Android Studio のデバッグと計測で使う)。
add_compile_options("-fmacro-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}/=")

# ---- SDL2 (libSDL2.so) -------------------------------------------------------
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory(SDL2)

# ---- Neko Project II 0.86 (libmain.so) ---------------------------------------
set(NP2 ${CMAKE_CURRENT_SOURCE_DIR}/np2)
set(PORT ${CMAKE_CURRENT_SOURCE_DIR}/port)

# CPU コア: OFF = i286c (0.86 の Android テンプレートと同じ), ON = IA-32
option(NP2_IA32 "Use IA-32 CPU core" OFF)
option(NP2_TLB_HOSTPTR "ANDROID-TLB: Read and write ordinary RAM directly without going through the TLB functions (IA-32 only)" ON)
option(NP2_TLB_VERIFY "ANDROID-TLB: Test build. Check every direct access against the original lookup (slow)" OFF)
option(NP2_FASTLOOP "ANDROID-FAST: Run common instructions in a dedicated loop (IA-32 only, needs NP2_TLB_HOSTPTR)" ON)
option(NP2_PGO "ANDROID-PGO: Optimize with the recorded profile in pgo/ (arm64-v8a, not Debug)" ON)
option(NP2_PGO_FASTLOOP "ANDROID-PGO: Use the profile for fastloop.c too" ON)
option(NP2_PGO_GENERATE "ANDROID-PGO: Test build. Record a profile (slow, see pgo/README.txt)" OFF)
option(NP2_FPU "ANDROID-FPU: Use the SoftFloat 3e x87 FPU from NP2kai (IA-32 only)" OFF)

file(GLOB NP2_SOURCES CONFIGURE_DEPENDS
    ${NP2}/calendar.c
    ${NP2}/keystat.c
    ${NP2}/nevent.c
    ${NP2}/pccore.c
    ${NP2}/statsave.c
    ${NP2}/timing.c
    ${NP2}/bios/*.c
    ${NP2}/cbus/*.c
    ${NP2}/codecnv/*.c
    ${NP2}/common/*.c
    ${NP2}/embed/*.c
    ${NP2}/embed/menu/*.c
    ${NP2}/embed/menubase/*.c
    ${NP2}/fdd/*.c
    # FDD・CD-ROM のイメージは np2kai の diskimage/ (CD-ROM の .nrg・実ドライブ・libcdio は取り込んでいない)
    ${NP2}/diskimage/*.c
    ${NP2}/diskimage/fd/*.c
    ${NP2}/diskimage/cd/*.c
    ${NP2}/font/*.c
    ${NP2}/generic/*.c
    ${NP2}/io/*.c
    ${NP2}/io/pci/*.c
    ${NP2}/lio/*.c
    ${NP2}/mem/*.c
    ${NP2}/sdl2/*.c
    ${NP2}/sdl2/*.cpp
    ${NP2}/sound/*.c
    ${NP2}/sound/getsnd/*.c
    ${NP2}/sound/vermouth/*.c
    ${NP2}/vram/*.c
    ${PORT}/*.c
)
# port/ に Android 用の実装があるものは上流の sdl2 版を外す
list(REMOVE_ITEM NP2_SOURCES
    ${NP2}/sdl2/taskmng.c
    ${NP2}/sdl2/mousemng.c
)

if(NP2_IA32)
    file(GLOB NP2_CPU_SOURCES CONFIGURE_DEPENDS
        ${NP2}/debugsub386.c
        ${NP2}/i386c/*.c
        ${NP2}/i386c/ia32/*.c
        ${NP2}/i386c/ia32/instructions/*.c
        # x11 版と同じく FPU はダミー実装 (fpemul.c は USE_FPU 前提で未検証)
        ${NP2}/i386c/ia32/instructions/fpu/fpdummy.c
        # ANDROID-WAB: ウィンドウアクセラレータ (PC-9821Xe10 内蔵 CL-GD5430)。NP21/W の wab/ から
        # Cirrus のエミュレーション (QEMU 由来、MIT) と wab.c (修正 BSD) だけを取り込んだ
        ${NP2}/wab/cirrus_vga.c
        ${NP2}/wab/wab.c
    )
    # ANDROID-LAN: LAN ボード (MELCO LGY-98)。NP21/W の network/ から lgy98.c だけを取り込み (QEMU の NE2000 由来、MIT)、
    # 外とつなぐ所 (NP21/W の net.c は Windows の TAP) は net_android.c (アプリの中の NAT、下の libslirp) に替えた
    list(APPEND NP2_CPU_SOURCES
        ${NP2}/network/lgy98.c
        ${NP2}/network/net_android.c
    )
    set(NP2_CPU_INCLUDES
        ${NP2}/i386c
        ${NP2}/i386c/ia32
        ${NP2}/i386c/ia32/instructions
        ${NP2}/i386c/ia32/instructions/fpu
        ${NP2}/wab
        ${NP2}/network
    )
    set(NP2_USE_SLIRP ON)
    # IA32_REBOOT_ON_PANIC: ia32_panic (トリプルフォルトなど) でアプリを終了せずにリセットする
    # (np2kai と同じ定義。Android 向けの処理は interface.c の ANDROID-CPU)
    set(NP2_CPU_DEFINES CPUCORE_IA32 IA32_REBOOT_ON_PANIC)
    # ANDROID-TLB: TLB に RAM の場所を覚えさせる近道 (i386c/README-ANDROID.txt)。OFF にすると元の読み書きに戻る
    if(NP2_TLB_HOSTPTR)
        list(APPEND NP2_CPU_DEFINES IA32_TLB_HOSTPTR)
        if(NP2_TLB_VERIFY)
            list(APPEND NP2_CPU_DEFINES IA32_TLB_HOSTPTR_VERIFY)
        endif()
    endif()
    # ANDROID-FAST: よく使う命令の専用のループ (ia32/fastloop.c)。OFF にすると全部 exec_1step で実行する
    if(NOT NP2_FASTLOOP)
        list(APPEND NP2_CPU_DEFINES IA32_NO_FASTLOOP)
    endif()
    # ANDROID-FPU: NP2_FPU=ON で NP2kai の SoftFloat 3e 版 FPU を入れる (486DX を名乗る)。
    # OFF なら今までどおり fpdummy.c だけ (486SX)。D8h〜DFh は起動時に fpu_initialize が差し替える
    if(NP2_FPU)
        file(GLOB NP2_FPU_SOURCES CONFIGURE_DEPENDS
            ${NP2}/i386c/ia32/instructions/fpu/softfloat3/*.c
        )
        list(APPEND NP2_CPU_SOURCES
            ${NP2}/i386c/ia32/instructions/fpu/fpemul_softfloat3.cpp
            ${NP2_FPU_SOURCES}
        )
        list(APPEND NP2_CPU_DEFINES USE_FPU SUPPORT_FPU_SOFTFLOAT3)
    endif()
else()
    file(GLOB NP2_CPU_SOURCES CONFIGURE_DEPENDS
        ${NP2}/debugsub.c
        ${NP2}/i286c/*.c
    )
    set(NP2_CPU_INCLUDES ${NP2}/i286c)
    set(NP2_CPU_DEFINES)
endif()

add_library(main SHARED ${NP2_SOURCES} ${NP2_CPU_SOURCES})

# np2kai の CD-ROM のコードは、トラック表 (_CDTRK) を np2kai の形で見る (fdd/sxsicd.h)
file(GLOB NP2_KAICD_SOURCES CONFIGURE_DEPENDS ${NP2}/diskimage/cddfile.c ${NP2}/diskimage/cd/*.c)
set_source_files_properties(${NP2_KAICD_SOURCES} PROPERTIES COMPILE_DEFINITIONS NP2KAI_CDTRK)

# NP21/W の Windows NT 用ホストドライブ (generic/hostdrvnt.c・hostdrvwincompat.c) は、UTF-16 の文字列 u"…" を
# 使うので C11 でビルドする (下の -std=gnu99 より後に付くので、こちらが効く)
set_source_files_properties(${NP2}/generic/hostdrvnt.c ${NP2}/generic/hostdrvwincompat.c
    PROPERTIES COMPILE_OPTIONS -std=gnu11)

# ANDROID-FAST: 命令ごとの関数が多く、-O3 では大きくなるだけなので -O2 にする (下の -O3 より後に付く)
if(NP2_IA32)
    set_source_files_properties(${NP2}/i386c/ia32/fastloop.c PROPERTIES COMPILE_OPTIONS "$<$<NOT:$<CONFIG:Debug>>:-O2>")
endif()

target_include_directories(main PRIVATE
    ${PORT}
    ${NP2}
    ${NP2}/cbus
    ${NP2}/common
    ${NP2}/embed
    ${NP2}/embed/menu
    ${NP2}/embed/menubase
    ${NP2}/generic
    ${NP2}/io
    ${NP2}/mem
    ${NP2}/sdl2
    ${NP2}/sound
    ${NP2}/vram
    ${NP2_CPU_INCLUDES}
)

target_compile_definitions(main PRIVATE ${NP2_CPU_DEFINES})

# 2012〜2016年頃のコードの警告のうち、無害で量の多いものだけを抑える。
# implicit-function-declaration / int-conversion / incompatible-pointer-types / implicit-int は
# clang の既定どおりエラーのままにする (64bit で関数の戻り値やポインタが 32bit に切り詰められる
# 種類のバグを、ビルド時に止めるため)。
target_compile_options(main PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-std=gnu99>
    -Wno-deprecated-declarations
    -Wno-parentheses
    -Wno-dangling-else
    -fno-strict-aliasing
)

# 性能: リリース系は -O3 (NDK 既定の -O2 より後に付くので上書きされる)。デバッグ版は -O0 のまま。
# -Bsymbolic: libmain.so 内の関数呼び出しを PLT 経由でなく直接呼び出しにする。
# 実機 (Snapdragon 845) の計測で -O3 が約 5%、-Bsymbolic が約 12%、合わせて約 18% 速くなった。
# LTO (-flto=thin) は効果が誤差程度だったので使わない。
target_compile_options(main PRIVATE $<$<NOT:$<CONFIG:Debug>>:-O3>)
target_link_options(main PRIVATE -Wl,-Bsymbolic)

# ---- ANDROID-PGO: 実際に動かした記録を使う最適化 (pgo/README.txt) ------------------------------
# static な関数の名前には、既定ではソースのフルパスが付く。記録に PC のフォルダのパスが入り、別のフォルダでは
# 記録が合わなくなるので、ファイル名だけにする (記録を取るときと使うときで同じにする)。
set(NP2_PROFDATA ${CMAKE_CURRENT_SOURCE_DIR}/pgo/np2-${ANDROID_ABI}.profdata)
set(NP2_PGO_NAMES "SHELL:-mllvm -static-func-full-module-prefix=false")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    # -O0 では使わない
elseif(NP2_PGO_GENERATE)
    message(STATUS "ANDROID-PGO: recording build")
    target_compile_definitions(main PRIVATE NP2_PGO_GENERATE)
    target_compile_options(main PRIVATE -fprofile-generate ${NP2_PGO_NAMES})
    target_link_options(main PRIVATE -fprofile-generate)
elseif(NP2_PGO AND EXISTS ${NP2_PROFDATA})
    message(STATUS "ANDROID-PGO: using ${NP2_PROFDATA}")
    # -pgso=false: 記録で動かなかった所を、大きさ優先 (遅いコード) にしない
    target_compile_options(main PRIVATE -fprofile-use=${NP2_PROFDATA} ${NP2_PGO_NAMES} "SHELL:-mllvm -pgso=false")
    # fastloop.c (ANDROID-FAST) は、次の命令の関数へ表から進む所が多い。よく来る行き先と比べる命令が全部の所に
    # 増えるだけなので、その最適化 (icp) は止める
    if(NP2_IA32 AND NP2_PGO_FASTLOOP)
        set_property(SOURCE ${NP2}/i386c/ia32/fastloop.c APPEND PROPERTY COMPILE_OPTIONS -mllvm -disable-icp)
    elseif(NP2_IA32)
        set_property(SOURCE ${NP2}/i386c/ia32/fastloop.c APPEND PROPERTY COMPILE_OPTIONS -fno-profile-use)
    endif()
    set_property(SOURCE ${NP2_SOURCES} ${NP2_CPU_SOURCES} APPEND PROPERTY OBJECT_DEPENDS ${NP2_PROFDATA})
endif()

target_link_libraries(main PRIVATE SDL2 log android)

# ---- ANDROID-LAN: libslirp (アプリの中の NAT・DHCP・DNS、BSD-3-Clause) -----------------------
# libslirp 4.9.8 の src/ をそのまま取り込み、glib は使う所だけを libslirp/glib/ の代わりで済ませる
# (glib.h・glib_shim.c)。Android 用の修正 (DNS、家の LAN へ届かない) は SLIRP_ANDROID_LAN の所 (ANDROID-LAN の印)。
if(NP2_USE_SLIRP)
    set(SLIRP ${CMAKE_CURRENT_SOURCE_DIR}/libslirp)
    file(GLOB SLIRP_SOURCES CONFIGURE_DEPENDS ${SLIRP}/src/*.c)
    add_library(slirp STATIC ${SLIRP_SOURCES} ${SLIRP}/glib/glib_shim.c)
    target_include_directories(slirp PRIVATE ${SLIRP}/glib ${SLIRP}/src)
    target_compile_definitions(slirp PRIVATE BUILDING_LIBSLIRP G_LOG_DOMAIN="Slirp" SLIRP_ANDROID_LAN)
    target_compile_options(slirp PRIVATE -std=gnu99 -Wno-unused-parameter)
    target_link_libraries(main PRIVATE slirp)
endif()
