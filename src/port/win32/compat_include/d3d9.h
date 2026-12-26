/* Clean-room minimal D3D9 COM-ABI compatibility header for bat-bricks (M2/M3). */
#pragma once

#include <windows.h>

#define D3D_SDK_VERSION 32
#define D3D_OK S_OK
#define D3DERR_DEVICELOST ((HRESULT)0x88760868)
#define D3DERR_DEVICENOTRESET ((HRESULT)0x88760869)
#define D3DERR_INVALIDCALL ((HRESULT)0x8876086C)

#define D3DADAPTER_DEFAULT 0u
#define D3DCLEAR_TARGET 0x00000001u
#define D3DCLEAR_ZBUFFER 0x00000002u
#define D3DCLEAR_STENCIL 0x00000004u
#define D3DCREATE_FPU_PRESERVE 0x00000002u
#define D3DCREATE_MULTITHREADED 0x00000004u
#define D3DCREATE_PUREDEVICE 0x00000010u
#define D3DCREATE_SOFTWARE_VERTEXPROCESSING 0x00000020u
#define D3DCREATE_HARDWARE_VERTEXPROCESSING 0x00000040u
#define D3DCREATE_MIXED_VERTEXPROCESSING 0x00000080u
#define D3DDEVCAPS_HWTRANSFORMANDLIGHT 0x00010000u
#define D3DLOCK_READONLY 0x00000010u
#define D3DSGR_CALIBRATE 0x00000001u
#define D3DDECL_END() { 0xFF, 0, D3DDECLTYPE_UNUSED, 0, 0, 0 }

typedef DWORD D3DCOLOR;

typedef enum _D3DDEVTYPE {
  D3DDEVTYPE_HAL = 1,
  D3DDEVTYPE_REF = 2,
  D3DDEVTYPE_SW = 3,
  D3DDEVTYPE_NULLREF = 4,
  D3DDEVTYPE_FORCE_DWORD = 0x7fffffff
} D3DDEVTYPE;

typedef enum _D3DFORMAT {
  D3DFMT_UNKNOWN = 0,
  D3DFMT_R8G8B8 = 20,
  D3DFMT_A8R8G8B8 = 21,
  D3DFMT_X8R8G8B8 = 22,
  D3DFMT_R5G6B5 = 23,
  D3DFMT_X1R5G5B5 = 24,
  D3DFMT_A1R5G5B5 = 25,
  D3DFMT_A4R4G4B4 = 26,
  D3DFMT_A8 = 28,
  D3DFMT_L8 = 50,
  D3DFMT_D16_LOCKABLE = 70,
  D3DFMT_D32 = 71,
  D3DFMT_D15S1 = 73,
  D3DFMT_D24S8 = 75,
  D3DFMT_D24X8 = 77,
  D3DFMT_D16 = 80,
  D3DFMT_INDEX16 = 101,
  D3DFMT_INDEX32 = 102,
  D3DFMT_A16B16G16R16F = 113,
  D3DFMT_R32F = 114,
  D3DFMT_A32B32G32R32F = 116,
  D3DFMT_DXT1 = MAKEFOURCC('D','X','T','1'),
  D3DFMT_DXT2 = MAKEFOURCC('D','X','T','2'),
  D3DFMT_DXT3 = MAKEFOURCC('D','X','T','3'),
  D3DFMT_DXT4 = MAKEFOURCC('D','X','T','4'),
  D3DFMT_DXT5 = MAKEFOURCC('D','X','T','5'),
  D3DFMT_FORCE_DWORD = 0x7fffffff
} D3DFORMAT;

typedef enum _D3DMULTISAMPLE_TYPE {
  D3DMULTISAMPLE_NONE = 0,
  D3DMULTISAMPLE_NONMASKABLE = 1,
  D3DMULTISAMPLE_2_SAMPLES = 2,
  D3DMULTISAMPLE_4_SAMPLES = 4,
  D3DMULTISAMPLE_FORCE_DWORD = 0x7fffffff
} D3DMULTISAMPLE_TYPE;

typedef enum _D3DSWAPEFFECT {
  D3DSWAPEFFECT_DISCARD = 1,
  D3DSWAPEFFECT_FLIP = 2,
  D3DSWAPEFFECT_COPY = 3,
  D3DSWAPEFFECT_FORCE_DWORD = 0x7fffffff
} D3DSWAPEFFECT;

typedef enum _D3DPOOL {
  D3DPOOL_DEFAULT = 0,
  D3DPOOL_MANAGED = 1,
  D3DPOOL_SYSTEMMEM = 2,
  D3DPOOL_SCRATCH = 3,
  D3DPOOL_FORCE_DWORD = 0x7fffffff
} D3DPOOL;

typedef enum _D3DRESOURCETYPE {
  D3DRTYPE_SURFACE = 1,
  D3DRTYPE_VOLUME = 2,
  D3DRTYPE_TEXTURE = 3,
  D3DRTYPE_VOLUMETEXTURE = 4,
  D3DRTYPE_CUBETEXTURE = 5,
  D3DRTYPE_VERTEXBUFFER = 6,
  D3DRTYPE_INDEXBUFFER = 7,
  D3DRTYPE_FORCE_DWORD = 0x7fffffff
} D3DRESOURCETYPE;

typedef enum _D3DBACKBUFFER_TYPE {
  D3DBACKBUFFER_TYPE_MONO = 0,
  D3DBACKBUFFER_TYPE_LEFT = 1,
  D3DBACKBUFFER_TYPE_RIGHT = 2,
  D3DBACKBUFFER_TYPE_FORCE_DWORD = 0x7fffffff
} D3DBACKBUFFER_TYPE;

typedef enum _D3DPRIMITIVETYPE {
  D3DPT_POINTLIST = 1,
  D3DPT_LINELIST = 2,
  D3DPT_LINESTRIP = 3,
  D3DPT_TRIANGLELIST = 4,
  D3DPT_TRIANGLESTRIP = 5,
  D3DPT_TRIANGLEFAN = 6,
  D3DPT_FORCE_DWORD = 0x7fffffff
} D3DPRIMITIVETYPE;

typedef enum _D3DTRANSFORMSTATETYPE {
  D3DTS_VIEW = 2,
  D3DTS_PROJECTION = 3,
  D3DTS_TEXTURE0 = 16,
  D3DTS_WORLD = 256,
  D3DTS_FORCE_DWORD = 0x7fffffff
} D3DTRANSFORMSTATETYPE;

typedef enum _D3DRENDERSTATETYPE {
  D3DRS_ZENABLE = 7,
  D3DRS_FILLMODE = 8,
  D3DRS_SHADEMODE = 9,
  D3DRS_ZWRITEENABLE = 14,
  D3DRS_ALPHATESTENABLE = 15,
  D3DRS_SRCBLEND = 19,
  D3DRS_DESTBLEND = 20,
  D3DRS_CULLMODE = 22,
  D3DRS_ZFUNC = 23,
  D3DRS_ALPHAREF = 24,
  D3DRS_ALPHAFUNC = 25,
  D3DRS_ALPHABLENDENABLE = 27,
  D3DRS_FOGENABLE = 28,
  D3DRS_STENCILENABLE = 52,
  D3DRS_STENCILFAIL = 53,
  D3DRS_STENCILZFAIL = 54,
  D3DRS_STENCILPASS = 55,
  D3DRS_STENCILFUNC = 56,
  D3DRS_STENCILREF = 57,
  D3DRS_STENCILMASK = 58,
  D3DRS_STENCILWRITEMASK = 59,
  D3DRS_CLIPPING = 136,
  D3DRS_LIGHTING = 137,
  D3DRS_MULTISAMPLEANTIALIAS = 161,
  D3DRS_COLORWRITEENABLE = 168,
  D3DRS_BLENDOP = 171,
  D3DRS_SCISSORTESTENABLE = 174,
  D3DRS_TWOSIDEDSTENCILMODE = 185,
  D3DRS_CCW_STENCILFAIL = 186,
  D3DRS_CCW_STENCILZFAIL = 187,
  D3DRS_CCW_STENCILPASS = 188,
  D3DRS_CCW_STENCILFUNC = 189,
  D3DRS_COLORWRITEENABLE1 = 190,
  D3DRS_COLORWRITEENABLE2 = 191,
  D3DRS_COLORWRITEENABLE3 = 192,
  D3DRS_FORCE_DWORD = 0x7fffffff
} D3DRENDERSTATETYPE;

typedef enum _D3DTEXTURESTAGESTATETYPE {
  D3DTSS_COLOROP = 1,
  D3DTSS_FORCE_DWORD = 0x7fffffff
} D3DTEXTURESTAGESTATETYPE;

typedef enum _D3DSAMPLERSTATETYPE {
  D3DSAMP_ADDRESSU = 1,
  D3DSAMP_ADDRESSV = 2,
  D3DSAMP_ADDRESSW = 3,
  D3DSAMP_BORDERCOLOR = 4,
  D3DSAMP_MAGFILTER = 5,
  D3DSAMP_MINFILTER = 6,
  D3DSAMP_MIPFILTER = 7,
  D3DSAMP_MIPMAPLODBIAS = 8,
  D3DSAMP_MAXMIPLEVEL = 9,
  D3DSAMP_MAXANISOTROPY = 10,
  D3DSAMP_SRGBTEXTURE = 11,
  D3DSAMP_FORCE_DWORD = 0x7fffffff
} D3DSAMPLERSTATETYPE;

typedef enum _D3DTEXTUREFILTERTYPE {
  D3DTEXF_NONE = 0,
  D3DTEXF_POINT = 1,
  D3DTEXF_LINEAR = 2,
  D3DTEXF_ANISOTROPIC = 3,
  D3DTEXF_FORCE_DWORD = 0x7fffffff
} D3DTEXTUREFILTERTYPE;

typedef enum _D3DTEXTUREADDRESS {
  D3DTADDRESS_WRAP = 1,
  D3DTADDRESS_MIRROR = 2,
  D3DTADDRESS_CLAMP = 3,
  D3DTADDRESS_BORDER = 4,
  D3DTADDRESS_FORCE_DWORD = 0x7fffffff
} D3DTEXTUREADDRESS;

typedef enum _D3DBLEND {
  D3DBLEND_ZERO = 1,
  D3DBLEND_ONE = 2,
  D3DBLEND_SRCCOLOR = 3,
  D3DBLEND_INVSRCCOLOR = 4,
  D3DBLEND_SRCALPHA = 5,
  D3DBLEND_INVSRCALPHA = 6,
  D3DBLEND_DESTALPHA = 7,
  D3DBLEND_INVDESTALPHA = 8,
  D3DBLEND_FORCE_DWORD = 0x7fffffff
} D3DBLEND;

typedef enum _D3DCULL {
  D3DCULL_NONE = 1,
  D3DCULL_CW = 2,
  D3DCULL_CCW = 3,
  D3DCULL_FORCE_DWORD = 0x7fffffff
} D3DCULL;

typedef enum _D3DSTATEBLOCKTYPE {
  D3DSBT_ALL = 1,
  D3DSBT_PIXELSTATE = 2,
  D3DSBT_VERTEXSTATE = 3,
  D3DSBT_FORCE_DWORD = 0x7fffffff
} D3DSTATEBLOCKTYPE;

typedef enum _D3DQUERYTYPE {
  D3DQUERYTYPE_EVENT = 8,
  D3DQUERYTYPE_OCCLUSION = 9,
  D3DQUERYTYPE_FORCE_DWORD = 0x7fffffff
} D3DQUERYTYPE;

typedef enum _D3DDECLTYPE {
  D3DDECLTYPE_FLOAT1 = 0,
  D3DDECLTYPE_FLOAT2 = 1,
  D3DDECLTYPE_FLOAT3 = 2,
  D3DDECLTYPE_FLOAT4 = 3,
  D3DDECLTYPE_D3DCOLOR = 4,
  D3DDECLTYPE_UBYTE4 = 5,
  D3DDECLTYPE_SHORT2 = 6,
  D3DDECLTYPE_SHORT4 = 7,
  D3DDECLTYPE_UBYTE4N = 8,
  D3DDECLTYPE_SHORT2N = 9,
  D3DDECLTYPE_SHORT4N = 10,
  D3DDECLTYPE_USHORT2N = 11,
  D3DDECLTYPE_USHORT4N = 12,
  D3DDECLTYPE_UDEC3 = 13,
  D3DDECLTYPE_DEC3N = 14,
  D3DDECLTYPE_FLOAT16_2 = 15,
  D3DDECLTYPE_FLOAT16_4 = 16,
  D3DDECLTYPE_UNUSED = 17
} D3DDECLTYPE;

typedef enum _D3DDECLUSAGE {
  D3DDECLUSAGE_POSITION = 0,
  D3DDECLUSAGE_BLENDWEIGHT = 1,
  D3DDECLUSAGE_BLENDINDICES = 2,
  D3DDECLUSAGE_NORMAL = 3,
  D3DDECLUSAGE_PSIZE = 4,
  D3DDECLUSAGE_TEXCOORD = 5,
  D3DDECLUSAGE_TANGENT = 6,
  D3DDECLUSAGE_BINORMAL = 7,
  D3DDECLUSAGE_TESSFACTOR = 8,
  D3DDECLUSAGE_POSITIONT = 9,
  D3DDECLUSAGE_COLOR = 10,
  D3DDECLUSAGE_FOG = 11,
  D3DDECLUSAGE_DEPTH = 12,
  D3DDECLUSAGE_SAMPLE = 13
} D3DDECLUSAGE;

typedef struct _D3DVECTOR {
  float x, y, z;
} D3DVECTOR;

typedef struct _D3DCOLORVALUE {
  float r, g, b, a;
} D3DCOLORVALUE;

typedef struct _D3DMATRIX {
  union {
    struct {
      float _11, _12, _13, _14;
      float _21, _22, _23, _24;
      float _31, _32, _33, _34;
      float _41, _42, _43, _44;
    };
    float m[4][4];
  };
} D3DMATRIX;

typedef struct _D3DVIEWPORT9 {
  DWORD X;
  DWORD Y;
  DWORD Width;
  DWORD Height;
  float MinZ;
  float MaxZ;
} D3DVIEWPORT9;

typedef struct _D3DRECT {
  LONG x1, y1, x2, y2;
} D3DRECT;

typedef struct _D3DLOCKED_RECT {
  INT Pitch;
  void *pBits;
} D3DLOCKED_RECT;

typedef struct _D3DSURFACE_DESC {
  D3DFORMAT Format;
  D3DRESOURCETYPE Type;
  DWORD Usage;
  D3DPOOL Pool;
  D3DMULTISAMPLE_TYPE MultiSampleType;
  DWORD MultiSampleQuality;
  UINT Width;
  UINT Height;
} D3DSURFACE_DESC;

typedef struct _D3DDISPLAYMODE {
  UINT Width;
  UINT Height;
  UINT RefreshRate;
  D3DFORMAT Format;
} D3DDISPLAYMODE;

typedef struct _D3DPRESENT_PARAMETERS_ {
  UINT BackBufferWidth;
  UINT BackBufferHeight;
  D3DFORMAT BackBufferFormat;
  UINT BackBufferCount;
  D3DMULTISAMPLE_TYPE MultiSampleType;
  DWORD MultiSampleQuality;
  D3DSWAPEFFECT SwapEffect;
  HWND hDeviceWindow;
  BOOL Windowed;
  BOOL EnableAutoDepthStencil;
  D3DFORMAT AutoDepthStencilFormat;
  DWORD Flags;
  UINT FullScreen_RefreshRateInHz;
  UINT PresentationInterval;
} D3DPRESENT_PARAMETERS;

typedef struct _D3DDEVICE_CREATION_PARAMETERS {
  UINT AdapterOrdinal;
  D3DDEVTYPE DeviceType;
  HWND hFocusWindow;
  DWORD BehaviorFlags;
} D3DDEVICE_CREATION_PARAMETERS;

typedef struct _D3DADAPTER_IDENTIFIER9 {
  char Driver[512];
  char Description[512];
  char DeviceName[32];
  LARGE_INTEGER DriverVersion;
  DWORD VendorId;
  DWORD DeviceId;
  DWORD SubSysId;
  DWORD Revision;
  GUID DeviceIdentifier;
  DWORD WHQLLevel;
} D3DADAPTER_IDENTIFIER9;

typedef struct _D3DVSHADERCAPS2_0 {
  DWORD Caps;
  INT DynamicFlowControlDepth;
  INT NumTemps;
  INT StaticFlowControlDepth;
} D3DVSHADERCAPS2_0;

typedef struct _D3DPSHADERCAPS2_0 {
  DWORD Caps;
  INT DynamicFlowControlDepth;
  INT NumTemps;
  INT StaticFlowControlDepth;
  INT NumInstructionSlots;
} D3DPSHADERCAPS2_0;

typedef struct _D3DCAPS9 {
  D3DDEVTYPE DeviceType;
  UINT AdapterOrdinal;
  DWORD Caps;
  DWORD Caps2;
  DWORD Caps3;
  DWORD PresentationIntervals;
  DWORD CursorCaps;
  DWORD DevCaps;
  DWORD PrimitiveMiscCaps;
  DWORD RasterCaps;
  DWORD ZCmpCaps;
  DWORD SrcBlendCaps;
  DWORD DestBlendCaps;
  DWORD AlphaCmpCaps;
  DWORD ShadeCaps;
  DWORD TextureCaps;
  DWORD TextureFilterCaps;
  DWORD CubeTextureFilterCaps;
  DWORD VolumeTextureFilterCaps;
  DWORD TextureAddressCaps;
  DWORD VolumeTextureAddressCaps;
  DWORD LineCaps;
  DWORD MaxTextureWidth;
  DWORD MaxTextureHeight;
  DWORD MaxVolumeExtent;
  DWORD MaxTextureRepeat;
  DWORD MaxTextureAspectRatio;
  DWORD MaxAnisotropy;
  float MaxVertexW;
  float GuardBandLeft;
  float GuardBandTop;
  float GuardBandRight;
  float GuardBandBottom;
  float ExtentsAdjust;
  DWORD StencilCaps;
  DWORD FVFCaps;
  DWORD TextureOpCaps;
  DWORD MaxTextureBlendStages;
  DWORD MaxSimultaneousTextures;
  DWORD VertexProcessingCaps;
  DWORD MaxActiveLights;
  DWORD MaxUserClipPlanes;
  DWORD MaxVertexBlendMatrices;
  DWORD MaxVertexBlendMatrixIndex;
  float MaxPointSize;
  DWORD MaxPrimitiveCount;
  DWORD MaxVertexIndex;
  DWORD MaxStreams;
  DWORD MaxStreamStride;
  DWORD VertexShaderVersion;
  DWORD MaxVertexShaderConst;
  DWORD PixelShaderVersion;
  float PixelShader1xMaxValue;
  DWORD DevCaps2;
  float MaxNpatchTessellationLevel;
  DWORD Reserved5;
  UINT MasterAdapterOrdinal;
  UINT AdapterOrdinalInGroup;
  UINT NumberOfAdaptersInGroup;
  DWORD DeclTypes;
  DWORD NumSimultaneousRTs;
  DWORD StretchRectFilterCaps;
  D3DVSHADERCAPS2_0 VS20Caps;
  D3DPSHADERCAPS2_0 PS20Caps;
  DWORD VertexTextureFilterCaps;
  DWORD MaxVShaderInstructionsExecuted;
  DWORD MaxPShaderInstructionsExecuted;
  DWORD MaxVertexShader30InstructionSlots;
  DWORD MaxPixelShader30InstructionSlots;
} D3DCAPS9;

typedef struct _D3DGAMMARAMP {
  WORD red[256];
  WORD green[256];
  WORD blue[256];
} D3DGAMMARAMP;

typedef struct _D3DRASTER_STATUS {
  BOOL InVBlank;
  UINT ScanLine;
} D3DRASTER_STATUS;

typedef struct _D3DMATERIAL9 {
  D3DCOLORVALUE Diffuse;
  D3DCOLORVALUE Ambient;
  D3DCOLORVALUE Specular;
  D3DCOLORVALUE Emissive;
  float Power;
} D3DMATERIAL9;

typedef struct _D3DLIGHT9 {
  DWORD Type;
  D3DCOLORVALUE Diffuse;
  D3DCOLORVALUE Specular;
  D3DCOLORVALUE Ambient;
  D3DVECTOR Position;
  D3DVECTOR Direction;
  float Range;
  float Falloff;
  float Attenuation0;
  float Attenuation1;
  float Attenuation2;
  float Theta;
  float Phi;
} D3DLIGHT9;

typedef struct _D3DCLIPSTATUS9 {
  DWORD ClipUnion;
  DWORD ClipIntersection;
} D3DCLIPSTATUS9;

typedef struct _D3DVERTEXELEMENT9 {
  WORD Stream;
  WORD Offset;
  BYTE Type;
  BYTE Method;
  BYTE Usage;
  BYTE UsageIndex;
} D3DVERTEXELEMENT9;

typedef struct _D3DRECTPATCH_INFO {
  UINT StartVertexOffsetWidth;
  UINT StartVertexOffsetHeight;
  UINT Width;
  UINT Height;
  UINT Stride;
  DWORD Basis;
  DWORD Degree;
} D3DRECTPATCH_INFO;

typedef struct _D3DTRIPATCH_INFO {
  UINT StartVertexOffset;
  UINT NumVertices;
  DWORD Basis;
  DWORD Degree;
} D3DTRIPATCH_INFO;

#ifdef __cplusplus
struct IDirect3D9;
struct IDirect3DDevice9;
struct IDirect3DSwapChain9;
struct IDirect3DResource9;
struct IDirect3DSurface9;
struct IDirect3DBaseTexture9;
struct IDirect3DTexture9;
struct IDirect3DVolumeTexture9;
struct IDirect3DCubeTexture9;
struct IDirect3DVertexBuffer9;
struct IDirect3DIndexBuffer9;
struct IDirect3DStateBlock9;
struct IDirect3DVertexDeclaration9;
struct IDirect3DVertexShader9;
struct IDirect3DPixelShader9;
struct IDirect3DQuery9;

struct IDirect3DResource9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **ppDevice) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID refguid, const void *pData, DWORD SizeOfData, DWORD Flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID refguid, void *pData, DWORD *pSizeOfData) = 0;
  virtual HRESULT STDMETHODCALLTYPE FreePrivateData(REFGUID refguid) = 0;
  virtual DWORD STDMETHODCALLTYPE SetPriority(DWORD PriorityNew) = 0;
  virtual DWORD STDMETHODCALLTYPE GetPriority(void) = 0;
  virtual void STDMETHODCALLTYPE PreLoad(void) = 0;
  virtual D3DRESOURCETYPE STDMETHODCALLTYPE GetType(void) = 0;
};

struct IDirect3DSurface9 : public IDirect3DResource9 {
  virtual HRESULT STDMETHODCALLTYPE GetContainer(REFIID riid, void **ppContainer) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC *pDesc) = 0;
  virtual HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE UnlockRect(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDC(HDC *phdc) = 0;
  virtual HRESULT STDMETHODCALLTYPE ReleaseDC(HDC hdc) = 0;
};

struct IDirect3DBaseTexture9 : public IDirect3DResource9 {
  virtual DWORD STDMETHODCALLTYPE SetLOD(DWORD LODNew) = 0;
  virtual DWORD STDMETHODCALLTYPE GetLOD(void) = 0;
  virtual DWORD STDMETHODCALLTYPE GetLevelCount(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetAutoGenFilterType(D3DTEXTUREFILTERTYPE FilterType) = 0;
  virtual D3DTEXTUREFILTERTYPE STDMETHODCALLTYPE GetAutoGenFilterType(void) = 0;
  virtual void STDMETHODCALLTYPE GenerateMipSubLevels(void) = 0;
};

struct IDirect3DTexture9 : public IDirect3DBaseTexture9 {
  virtual HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT Level, IDirect3DSurface9 **ppSurfaceLevel) = 0;
  virtual HRESULT STDMETHODCALLTYPE LockRect(UINT Level, D3DLOCKED_RECT *pLockedRect, const RECT *pRect, DWORD Flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE UnlockRect(UINT Level) = 0;
  virtual HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT *pDirtyRect) = 0;
};

typedef enum _D3DCUBEMAP_FACES {
  D3DCUBEMAP_FACE_POSITIVE_X = 0,
  D3DCUBEMAP_FACE_NEGATIVE_X = 1,
  D3DCUBEMAP_FACE_POSITIVE_Y = 2,
  D3DCUBEMAP_FACE_NEGATIVE_Y = 3,
  D3DCUBEMAP_FACE_POSITIVE_Z = 4,
  D3DCUBEMAP_FACE_NEGATIVE_Z = 5
} D3DCUBEMAP_FACES;

struct IDirect3DVolumeTexture9 : public IDirect3DBaseTexture9 {};
struct IDirect3DCubeTexture9 : public IDirect3DBaseTexture9 {
  virtual HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT Level, D3DSURFACE_DESC *pDesc) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCubeMapSurface(D3DCUBEMAP_FACES FaceType, UINT Level,
                                                      IDirect3DSurface9 **ppCubeMapSurface) = 0;
  virtual HRESULT STDMETHODCALLTYPE LockRect(D3DCUBEMAP_FACES FaceType, UINT Level, D3DLOCKED_RECT *pLockedRect,
                                             const RECT *pRect, DWORD Flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE UnlockRect(D3DCUBEMAP_FACES FaceType, UINT Level) = 0;
  virtual HRESULT STDMETHODCALLTYPE AddDirtyRect(D3DCUBEMAP_FACES FaceType, const RECT *pDirtyRect) = 0;
};
struct IDirect3DVertexBuffer9 : public IDirect3DResource9 {
  virtual HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, void **ppbData, DWORD Flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE Unlock(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDesc(void *pDesc) = 0;
};
struct IDirect3DIndexBuffer9 : public IDirect3DResource9 {
  virtual HRESULT STDMETHODCALLTYPE Lock(UINT OffsetToLock, UINT SizeToLock, void **ppbData, DWORD Flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE Unlock(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDesc(void *pDesc) = 0;
};
struct IDirect3DSwapChain9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE Present(const RECT *s, const RECT *d, HWND w, const RGNDATA *r, DWORD f) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFrontBufferData(IDirect3DSurface9 *pDest) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT i, D3DBACKBUFFER_TYPE t, IDirect3DSurface9 **pp) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetRasterStatus(D3DRASTER_STATUS *p) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE *p) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **pp) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPresentParameters(D3DPRESENT_PARAMETERS *p) = 0;
};
struct IDirect3DStateBlock9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **pp) = 0;
  virtual HRESULT STDMETHODCALLTYPE Capture(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE Apply(void) = 0;
};
struct IDirect3DVertexDeclaration9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **pp) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDeclaration(D3DVERTEXELEMENT9 *p, UINT *n) = 0;
};
struct IDirect3DVertexShader9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **pp) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFunction(void *p, UINT *sz) = 0;
};
struct IDirect3DPixelShader9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **pp) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFunction(void *p, UINT *sz) = 0;
};
struct IDirect3DQuery9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9 **pp) = 0;
  virtual D3DQUERYTYPE STDMETHODCALLTYPE GetType(void) = 0;
  virtual DWORD STDMETHODCALLTYPE GetDataSize(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE Issue(DWORD flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetData(void *data, DWORD size, DWORD flags) = 0;
};

struct IDirect3D9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE RegisterSoftwareDevice(void *pInit) = 0;
  virtual UINT STDMETHODCALLTYPE GetAdapterCount(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT Adapter, DWORD Flags, D3DADAPTER_IDENTIFIER9 *pId) = 0;
  virtual UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT Adapter, D3DFORMAT Format) = 0;
  virtual HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT Adapter, D3DFORMAT Format, UINT Mode, D3DDISPLAYMODE *pMode) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT Adapter, D3DDISPLAYMODE *pMode) = 0;
  virtual HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT Adapter, D3DDEVTYPE DevType, D3DFORMAT AdapterFmt, D3DFORMAT BackFmt, BOOL Windowed) = 0;
  virtual HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT Adapter, D3DDEVTYPE DevType, D3DFORMAT AdapterFmt, DWORD Usage, D3DRESOURCETYPE RType, D3DFORMAT CheckFmt) = 0;
  virtual HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT Adapter, D3DDEVTYPE DevType, D3DFORMAT SurfFmt, BOOL Windowed, D3DMULTISAMPLE_TYPE MSType, DWORD *pQuality) = 0;
  virtual HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT Adapter, D3DDEVTYPE DevType, D3DFORMAT AdapterFmt, D3DFORMAT RTFmt, D3DFORMAT DSFmt) = 0;
  virtual HRESULT STDMETHODCALLTYPE CheckDeviceFormatConversion(UINT Adapter, D3DDEVTYPE DevType, D3DFORMAT SrcFmt, D3DFORMAT DstFmt) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT Adapter, D3DDEVTYPE DevType, D3DCAPS9 *pCaps) = 0;
  virtual HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT Adapter) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateDevice(UINT Adapter, D3DDEVTYPE DevType, HWND hFocus, DWORD Flags, D3DPRESENT_PARAMETERS *pPP, IDirect3DDevice9 **ppDev) = 0;
};

struct IDirect3DDevice9 : public IUnknown {
  virtual HRESULT STDMETHODCALLTYPE TestCooperativeLevel(void) = 0;
  virtual UINT STDMETHODCALLTYPE GetAvailableTextureMem(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE EvictManagedResources(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9 **ppD3D9) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9 *pCaps) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT iSwapChain, D3DDISPLAYMODE *pMode) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *pParams) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT XHot, UINT YHot, IDirect3DSurface9 *pCursor) = 0;
  virtual void STDMETHODCALLTYPE SetCursorPosition(int X, int Y, DWORD Flags) = 0;
  virtual BOOL STDMETHODCALLTYPE ShowCursor(BOOL bShow) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS *pPP, IDirect3DSwapChain9 **ppSC) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSwapChain(UINT iSwapChain, IDirect3DSwapChain9 **ppSC) = 0;
  virtual UINT STDMETHODCALLTYPE GetNumberOfSwapChains(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS *pPP) = 0;
  virtual HRESULT STDMETHODCALLTYPE Present(const RECT *pSrc, const RECT *pDst, HWND hWnd, const RGNDATA *pRgn) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT iSC, UINT iBB, D3DBACKBUFFER_TYPE Type, IDirect3DSurface9 **ppBB) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT iSC, D3DRASTER_STATUS *pStatus) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetDialogBoxMode(BOOL bEnable) = 0;
  virtual void STDMETHODCALLTYPE SetGammaRamp(UINT iSC, DWORD Flags, const D3DGAMMARAMP *pRamp) = 0;
  virtual void STDMETHODCALLTYPE GetGammaRamp(UINT iSC, D3DGAMMARAMP *pRamp) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateTexture(UINT W, UINT H, UINT Levels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DTexture9 **ppTex, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT W, UINT H, UINT D, UINT Levels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DVolumeTexture9 **ppTex, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT Edge, UINT Levels, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DCubeTexture9 **ppTex, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT Len, DWORD Usage, DWORD FVF, D3DPOOL Pool, IDirect3DVertexBuffer9 **ppVB, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT Len, DWORD Usage, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DIndexBuffer9 **ppIB, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT W, UINT H, D3DFORMAT Fmt, D3DMULTISAMPLE_TYPE MS, DWORD MSQ, BOOL Lockable, IDirect3DSurface9 **ppSurf, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT W, UINT H, D3DFORMAT Fmt, D3DMULTISAMPLE_TYPE MS, DWORD MSQ, BOOL Discard, IDirect3DSurface9 **ppSurf, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9 *pSrc, const RECT *pSrcR, IDirect3DSurface9 *pDst, const POINT *pDstP) = 0;
  virtual HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9 *pSrc, IDirect3DBaseTexture9 *pDst) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9 *pRT, IDirect3DSurface9 *pDst) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT iSC, IDirect3DSurface9 *pDst) = 0;
  virtual HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9 *pSrc, const RECT *pSrcR, IDirect3DSurface9 *pDst, const RECT *pDstR, D3DTEXTUREFILTERTYPE Filter) = 0;
  virtual HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9 *pSurf, const RECT *pRect, D3DCOLOR Color) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT W, UINT H, D3DFORMAT Fmt, D3DPOOL Pool, IDirect3DSurface9 **ppSurf, HANDLE *pShared) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD Idx, IDirect3DSurface9 *pRT) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD Idx, IDirect3DSurface9 **ppRT) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9 *pDS) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9 **ppDS) = 0;
  virtual HRESULT STDMETHODCALLTYPE BeginScene(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE EndScene(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE Clear(DWORD Count, const D3DRECT *pRects, DWORD Flags, D3DCOLOR Color, float Z, DWORD Stencil) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX *pMtx) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE State, D3DMATRIX *pMtx) = 0;
  virtual HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX *pMtx) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9 *pVP) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9 *pVP) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL9 *pMat) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9 *pMat) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetLight(DWORD Idx, const D3DLIGHT9 *pLight) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLight(DWORD Idx, D3DLIGHT9 *pLight) = 0;
  virtual HRESULT STDMETHODCALLTYPE LightEnable(DWORD Idx, BOOL Enable) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD Idx, BOOL *pEnable) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD Idx, const float *pPlane) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD Idx, float *pPlane) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE State, DWORD Value) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE State, DWORD *pValue) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE Type, IDirect3DStateBlock9 **ppSB) = 0;
  virtual HRESULT STDMETHODCALLTYPE BeginStateBlock(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9 **ppSB) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetClipStatus(const D3DCLIPSTATUS9 *pCS) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetClipStatus(D3DCLIPSTATUS9 *pCS) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetTexture(DWORD Stage, IDirect3DBaseTexture9 **ppTex) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetTexture(DWORD Stage, IDirect3DBaseTexture9 *pTex) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD *pVal) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Val) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD *pVal) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD Val) = 0;
  virtual HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD *pNumPasses) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT PalNum, const PALETTEENTRY *pEntries) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT PalNum, PALETTEENTRY *pEntries) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT PalNum) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT *pPalNum) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetScissorRect(const RECT *pRect) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetScissorRect(RECT *pRect) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL bSW) = 0;
  virtual BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetNPatchMode(float nSegments) = 0;
  virtual float STDMETHODCALLTYPE GetNPatchMode(void) = 0;
  virtual HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE Type, UINT StartV, UINT PrimCount) = 0;
  virtual HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE Type, INT BaseV, UINT MinV, UINT NumV, UINT StartI, UINT PrimCount) = 0;
  virtual HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE Type, UINT PrimCount, const void *pVData, UINT Stride) = 0;
  virtual HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE Type, UINT MinV, UINT NumV, UINT PrimCount, const void *pIData, D3DFORMAT IFmt, const void *pVData, UINT Stride) = 0;
  virtual HRESULT STDMETHODCALLTYPE ProcessVertices(UINT SrcStart, UINT DestIdx, UINT VCount, IDirect3DVertexBuffer9 *pDst, IDirect3DVertexDeclaration9 *pDecl, DWORD Flags) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(const D3DVERTEXELEMENT9 *pElems, IDirect3DVertexDeclaration9 **ppDecl) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9 *pDecl) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9 **ppDecl) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetFVF(DWORD FVF) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetFVF(DWORD *pFVF) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD *pFunc, IDirect3DVertexShader9 **ppShader) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9 *pShader) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9 **ppShader) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT StartReg, const float *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT StartReg, float *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT StartReg, const int *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT StartReg, int *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT StartReg, const BOOL *pData, UINT BoolCount) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT StartReg, BOOL *pData, UINT BoolCount) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetStreamSource(UINT StreamNum, IDirect3DVertexBuffer9 *pVB, UINT Offset, UINT Stride) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetStreamSource(UINT StreamNum, IDirect3DVertexBuffer9 **ppVB, UINT *pOffset, UINT *pStride) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT StreamNum, UINT Setting) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT StreamNum, UINT *pSetting) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9 *pIB) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9 **ppIB) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD *pFunc, IDirect3DPixelShader9 **ppShader) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9 *pShader) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9 **ppShader) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT StartReg, const float *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT StartReg, float *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT StartReg, const int *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT StartReg, int *pData, UINT Vec4Count) = 0;
  virtual HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT StartReg, const BOOL *pData, UINT BoolCount) = 0;
  virtual HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT StartReg, BOOL *pData, UINT BoolCount) = 0;
  virtual HRESULT STDMETHODCALLTYPE DrawRectPatch(UINT Handle, const float *pNumSegs, const D3DRECTPATCH_INFO *pInfo) = 0;
  virtual HRESULT STDMETHODCALLTYPE DrawTriPatch(UINT Handle, const float *pNumSegs, const D3DTRIPATCH_INFO *pInfo) = 0;
  virtual HRESULT STDMETHODCALLTYPE DeletePatch(UINT Handle) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE Type, IDirect3DQuery9 **ppQuery) = 0;
};

extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT SDKVersion);
#endif
