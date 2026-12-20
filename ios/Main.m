#import <UIKit/UIKit.h>
#import <MetalKit/MetalKit.h>
#import <QuartzCore/QuartzCore.h>
#import <GameController/GameController.h>
#import <AVFoundation/AVFoundation.h>
#include <TargetConditionals.h>
#include "HostSurface.h"
#include "GuestBridge.h"
#if HB_SAVE_PROBE
#include "GuestSave.h"
#endif
#include "SPUTextureHost.h"
#include "AlphaHost.h"
#include "HomebrewMenu.h"
#if HB_FRAME_TIMING
#include "FrameTiming.h"
#endif
#if TARGET_OS_SIMULATOR
#include "PadAVFixture.h"
#include "SceneInputRoute.h"
#endif
#include <math.h>

/* This view accepts pointer events only in its displayed framebuffer area. */
@interface TouchCanvas : MTKView
@property(nonatomic,copy) void (^onTouch)(CGPoint point, BOOL began);
@end
@implementation TouchCanvas
- (void)deliver:(NSSet<UITouch *> *)touches began:(BOOL)began {
    if (!self.onTouch || self.bounds.size.width<=0 || self.bounds.size.height<=0) return;
    CGPoint v=[[touches anyObject] locationInView:self];
    self.onTouch(CGPointMake(v.x/self.bounds.size.width,v.y/self.bounds.size.height),began);
}
- (void)touchesBegan:(NSSet<UITouch *> *)t withEvent:(UIEvent *)event { [self deliver:t began:YES]; }
- (void)touchesMoved:(NSSet<UITouch *> *)t withEvent:(UIEvent *)event { [self deliver:t began:NO]; }
@end

@interface HomebrewScreen : UIViewController <MTKViewDelegate>
- (void)runGuestInput:(uint32_t)input;
- (void)startFixtureIfPresent;
- (void)advanceFixture;
- (BOOL)playGuestPCM:(const HbAudioBlock *)pcm;
- (BOOL)drawSceneInView:(MTKView *)view drawable:(id<CAMetalDrawable>)drawable;
#if HB_FRAME_TIMING
- (void)profileSceneInView:(MTKView *)view start:(CFTimeInterval)start;
#endif
#if TARGET_OS_SIMULATOR
- (void)advanceMarkerProbe;
- (void)advancePadAVProbe;
#endif
@end
@implementation HomebrewScreen {
    TouchCanvas *_canvas; UILabel *_status, *_guide;
#if TARGET_OS_SIMULATOR
    UIImageView *_softwareCanvas;
    NSString *_sceneMarker,*_scanoutGuestHash;
    uint64_t _sequenceLeft;
    HBSceneInputPhase _sceneInputPhase;
    uint8_t _sequenceLeftPadX;
    unsigned _firstDisplayID; BOOL _isScanoutProbe,_advanceScanout,_isMarkerProbe;
    unsigned _markerStep; NSTimer *_markerTimer;
    BOOL _spuTextureProbe; NSTimer *_spuTextureTimer;
    BOOL _padAVProbe,_padAVFailed; unsigned _padAVStep;
    NSString *_padAVHash;
#endif
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _scenePipeline;
    id<MTLTexture> _sceneDepth;
    id<MTLDepthStencilState> _depthOff,_lessRead,_lessWrite;
    HBScene _scene;
    HBScanout _scanout;
    BOOL _showScene,_isDepthProbe;
    AVAudioEngine *_engine; AVAudioPlayerNode *_player,*_pcmPlayer; AVAudioPCMBuffer *_beep;
    AVAudioFormat *_pcmFormat;
    HBPointer _pointer; uint64_t _result;
    uint32_t _clearARGB, _lastInput;
    uint64_t _lastPadKey;
    HbPadSample _physicalSample;
    BOOL _physicalConnected,_usePhysicalPad;
    BOOL _ranInput, _showMenu;
    HBMenu _menu;
    HBGuestMachine _machine;
#if HB_SAVE_PROBE
    HBSaveDirectory *_saveDirectory;
#endif
    NSData *_bundleMesh,*_bundleMarker,*_texturePack,*_textureWorker,*_vmxFrameResource;
    BOOL _vmxFrameDemo;
    BOOL _spuTextureMailbox;
    BOOL _spuTextureDemo,_alphaDemo,_spuTextureFailed; unsigned _spuTextureStep;
    NSString *_alphaEvidenceDir,*_alphaRun,*_alphaGuestHash;
    CFTimeInterval _last;
#if HB_FRAME_TIMING
    HBFrameTiming _frameTiming;
    BOOL _timingMeasuring;
    CFTimeInterval _timingGuest;
#endif
}

- (void)viewDidLoad {
    [super viewDidLoad];
#if TARGET_OS_SIMULATOR
    _isScanoutProbe=[NSProcessInfo.processInfo.arguments containsObject:@"--hb-scanout-test"];
    _padAVProbe=[NSProcessInfo.processInfo.arguments containsObject:@"--hb-pad-av-test"];
    /* The bootstrap already executes a guest tick, before the Metal view is
     * attached. Never publish an unrequested center frame for a scene probe. */
    NSArray<NSString *> *sceneArgs=NSProcessInfo.processInfo.arguments;
    if (!_isScanoutProbe && ![sceneArgs containsObject:@"--hb-depth-test"] &&
        ([sceneArgs containsObject:@"--hb-scene-sequence"] || [sceneArgs containsObject:@"--hb-scene-left"]))
        _sceneInputPhase=HB_SCENE_SCRIPT_LEFT;
    else if ([sceneArgs containsObject:@"--hb-scene-right"]) _sceneInputPhase=HB_SCENE_SCRIPT_RIGHT;
#endif
    _isDepthProbe=[NSProcessInfo.processInfo.arguments containsObject:@"--hb-depth-test"];
    self.view.backgroundColor=[UIColor colorWithRed:.035 green:.045 blue:.07 alpha:1];
    _status=[UILabel new]; _guide=[UILabel new];
    for (UILabel *l in @[_status,_guide]) {
        l.numberOfLines=0; l.textColor=UIColor.whiteColor; l.textAlignment=NSTextAlignmentCenter;
        [self.view addSubview:l];
    }
#if TARGET_OS_SIMULATOR
    if (_padAVProbe) {
        NSURL *url=[NSBundle.mainBundle URLForResource:@"pad-av-manifest" withExtension:@"json"];
        NSData *manifest=url ? [NSData dataWithContentsOfURL:url] : nil;
        id info=manifest ? [NSJSONSerialization JSONObjectWithData:manifest options:0 error:NULL] : nil;
        if (![info isKindOfClass:NSDictionary.class] ||
            ![info[@"profile"] isEqual:@"original-psl1ght-pad-av"] ||
            ![info[@"guest_sha256"] isKindOfClass:NSString.class] ||
            [(NSString *)info[@"guest_sha256"] length]!=64) {
            _status.text=@"Missing original pad A/V build identity";return;
        }
        _padAVHash=info[@"guest_sha256"];
        _guide.text=@"Original soundboard with injected Simulator test input.";
    }
    if (_isScanoutProbe) {
        NSURL *url=[NSBundle.mainBundle URLForResource:@"scanout-manifest" withExtension:@"json"];
        NSData *manifest=url ? [NSData dataWithContentsOfURL:url] : nil;
        id info=manifest ? [NSJSONSerialization JSONObjectWithData:manifest options:0 error:NULL] : nil;
        if (![info isKindOfClass:NSDictionary.class] ||
            ![info[@"profile"] isEqual:@"original-psl1ght-gcm-scanout"] ||
            ![info[@"guest_sha256"] isKindOfClass:NSString.class] ||
            [(NSString *)info[@"guest_sha256"] length]!=64) {
            _status.text=@"Missing original scanout build identity";return;
        }
        _scanoutGuestHash=info[@"guest_sha256"];
    }
#endif
    _status.font=[UIFont monospacedSystemFontOfSize:16 weight:UIFontWeightSemibold];
    _guide.font=[UIFont systemFontOfSize:14];
    _pointer=(HBPointer){.5f,.5f,false}; _clearARGB=0xff142035u;
    _guide.text=@"Tap a row, or move the gamepad stick and press A.";
#if HB_SAVE_PROBE
    NSFileManager *manager=NSFileManager.defaultManager;
    NSURL *support=[manager URLForDirectory:NSApplicationSupportDirectory inDomain:NSUserDomainMask
                         appropriateForURL:nil create:YES error:NULL];
    NSURL *slot=[support URLByAppendingPathComponent:@"HomebrewAOT-SaveProbe" isDirectory:YES];
    if (slot && [manager createDirectoryAtURL:slot withIntermediateDirectories:YES attributes:nil error:NULL])
        _saveDirectory=hb_save_open(&_machine.files,slot.fileSystemRepresentation);
    if (!_saveDirectory) { _status.text=@"Homebrew save storage unavailable";return; }
    _guide.text=@"Tap to save the next count. Close and reopen to check it.";
#endif
    NSURL *meshURL=[NSBundle.mainBundle URLForResource:@"cell-valley" withExtension:@"mesh"];
    if(meshURL) {
        _bundleMesh=[NSData dataWithContentsOfURL:meshURL];
        if(_bundleMesh) cell_fs_mount(&_machine.files,"/app_home/cell-valley.mesh",_bundleMesh.bytes,_bundleMesh.length);
    }
    NSURL *vmxManifest=[NSBundle.mainBundle URLForResource:@"vmx-frame-manifest" withExtension:@"json"];
    if (vmxManifest) {
        NSData *manifest=[NSData dataWithContentsOfURL:vmxManifest];
        id info=manifest ? [NSJSONSerialization JSONObjectWithData:manifest options:0 error:NULL] : nil;
        NSURL *resource=[NSBundle.mainBundle URLForResource:@"vmx-frame" withExtension:@"rgba"];
        _vmxFrameResource=resource ? [NSData dataWithContentsOfURL:resource] : nil;
        if (![info isKindOfClass:NSDictionary.class] ||
            ![info[@"profile"] isEqual:@"original-psl1ght-vmx-frame"] ||
            _vmxFrameResource.length!=64 ||
            !cell_fs_mount(&_machine.files,"/app_home/vmx-frame.rgba",_vmxFrameResource.bytes,_vmxFrameResource.length)) {
            _status.text=@"Invalid original VMX strip resource";return;
        }
        _vmxFrameDemo=YES;
    }
    NSURL *markerURL=[NSBundle.mainBundle URLForResource:@"marker" withExtension:@"rgb"];
    if (markerURL) {
        _bundleMarker=[NSData dataWithContentsOfURL:markerURL];
        if (_bundleMarker.length==12 && cell_fs_mount(&_machine.files,"/app_home/marker.rgb",_bundleMarker.bytes,_bundleMarker.length)) {
            _guide.text=@"Move the marker with touch or the gamepad. Hold A to change its color.";
#if TARGET_OS_SIMULATOR
            _isMarkerProbe=[NSProcessInfo.processInfo.arguments containsObject:@"--hb-marker-test"];
#endif
        } else {
            _status.text=@"Invalid original marker palette";return;
        }
    }
    NSURL *textureProfile=[NSBundle.mainBundle URLForResource:@"spu-texture-manifest" withExtension:@"json"];
    if (textureProfile) {
        NSData *manifest=[NSData dataWithContentsOfURL:textureProfile];
        id info=manifest ? [NSJSONSerialization JSONObjectWithData:manifest options:0 error:NULL] : nil;
        _spuTextureMailbox=[info isKindOfClass:NSDictionary.class] &&
             [info[@"profile"] isEqual:@"original-psl1ght-spu-mailbox-texture"];
        if (!_spuTextureMailbox && (![info isKindOfClass:NSDictionary.class] ||
                                    ![info[@"profile"] isEqual:@"original-psl1ght-spu-indexed-texture"])) {
            _status.text=@"Invalid original SPU texture manifest";return;
        }
        NSURL *packURL=[NSBundle.mainBundle URLForResource:@"texture" withExtension:@"hbpack"];
        NSURL *workerURL=[NSBundle.mainBundle URLForResource:@"texture_worker" withExtension:@"elf"];
        _texturePack=packURL ? [NSData dataWithContentsOfURL:packURL] : nil;
        _textureWorker=workerURL ? [NSData dataWithContentsOfURL:workerURL] : nil;
        if (!hb_spu_texture_mount(&_machine,_texturePack.bytes,_texturePack.length,
                                  _textureWorker.bytes,_textureWorker.length,_spuTextureMailbox)) {
            _status.text=@"Invalid original SPU texture assets";return;
        }
        _spuTextureDemo=YES;
#if TARGET_OS_SIMULATOR
        _spuTextureProbe=[NSProcessInfo.processInfo.arguments containsObject:@"--hb-spu-texture-test"];
#endif
    }
    NSURL *alphaProfile=[NSBundle.mainBundle URLForResource:@"alpha-manifest" withExtension:@"json"];
    if (alphaProfile) {
        NSData *manifest=[NSData dataWithContentsOfURL:alphaProfile];
        id info=manifest ? [NSJSONSerialization JSONObjectWithData:manifest options:0 error:NULL] : nil;
        if (![info isKindOfClass:NSDictionary.class] ||
            ![info[@"profile"] isEqual:@"original-psl1ght-gcm-alpha"] ||
            ![info[@"guest_sha256"] isKindOfClass:NSString.class]) {
            _status.text=@"Invalid original alpha manifest";return;
        }
        _alphaGuestHash=info[@"guest_sha256"];
        _alphaRun=[[NSUUID UUID] UUIDString];
        _alphaDemo=YES;
#if TARGET_OS_SIMULATOR
        _spuTextureProbe=[NSProcessInfo.processInfo.arguments containsObject:@"--hb-alpha-test"];
        _alphaEvidenceDir=NSTemporaryDirectory();
#else
        NSString *documents=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
        _alphaEvidenceDir=[documents stringByAppendingPathComponent:
            [@"AlphaEvidence-" stringByAppendingString:_alphaRun]];
        if (!_alphaEvidenceDir || ![NSFileManager.defaultManager createDirectoryAtPath:_alphaEvidenceDir
             withIntermediateDirectories:YES attributes:nil error:NULL] ||
            ![manifest writeToFile:[_alphaEvidenceDir stringByAppendingPathComponent:@"alpha-manifest.json"] atomically:YES]) {
            _status.text=@"Cannot save alpha evidence";return;
        }
#endif
    }
#if HB_FRAME_TIMING
    [self runGuestInput:hb_guest_input(.05f,.5f,false)];
#else
    [self runGuestActivated:NO];
#endif
#if HB_SAVE_PROBE && TARGET_OS_SIMULATOR
    /* One operation per fresh process, through the same guest state and
     * save callback as a physical tap. Do not write the save in the harness. */
    NSArray<NSString *> *saveArgs=NSProcessInfo.processInfo.arguments;
    const BOOL readProbe=[saveArgs containsObject:@"--hb-save-check-read"];
    const BOOL writeProbe=[saveArgs containsObject:@"--hb-save-check-write"];
    if (readProbe != writeProbe) {
        const uint64_t initial=_result;
        if (writeProbe && _machine.failure==PPU_OK && !_machine.guest.opened)
            [self runGuestInput:hb_guest_input(.5f,.5f,true)];
        NSURL *identityURL=[NSBundle.mainBundle URLForResource:@"save-probe-identity" withExtension:@"json"];
        NSData *identity=identityURL ? [NSData dataWithContentsOfURL:identityURL] : nil;
        id manifest=identity ? [NSJSONSerialization JSONObjectWithData:identity options:0 error:NULL] : nil;
        if ([manifest isKindOfClass:NSDictionary.class]) {
            NSDictionary *proof=@{@"app_pid":@(NSProcessInfo.processInfo.processIdentifier),
                @"mode":writeProbe ? @"write" : @"read", @"guest_initial":@(initial),
                @"guest_result":@(_result), @"guest_failure":@(_machine.failure),
                @"guest_open":@((BOOL)_machine.guest.opened),
                @"slot_exists":@(_machine.files.save->exists), @"slot_size":@(_machine.files.save->length),
                @"identity":manifest};
            NSData *json=[NSJSONSerialization dataWithJSONObject:proof options:0 error:NULL];
            [json writeToFile:[NSTemporaryDirectory() stringByAppendingPathComponent:@"hb-save-proof.json"] atomically:YES];
        }
    }
#endif
    id<MTLDevice> dev=MTLCreateSystemDefaultDevice();
#if HB_FRAME_TIMING
    if (!dev) { _guide.text=@"Original timing fixture requires Metal.";return; }
#endif
#if TARGET_OS_SIMULATOR
    if ((_vmxFrameDemo || _padAVProbe) && !dev) { _status.text=@"Original fixture needs a Metal device";return; }
    if (!_vmxFrameDemo && !_padAVProbe && (!dev || [NSProcessInfo.processInfo.arguments containsObject:@"--hb-smoke-software"])) {
        _guide.text=@"Simulator software display. Tap a row to activate.";
        _softwareCanvas=[[UIImageView alloc] initWithFrame:CGRectZero];
        _softwareCanvas.userInteractionEnabled=YES;
        _softwareCanvas.layer.minificationFilter=kCAFilterNearest;
        _softwareCanvas.layer.magnificationFilter=kCAFilterNearest;
        UITapGestureRecognizer *tap=[[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(simulatorTap:)];
        [_softwareCanvas addGestureRecognizer:tap];
        [self.view addSubview:_softwareCanvas];
        [self refreshSoftwareCanvas];
        [self startFixtureIfPresent];
        [self activateSimulatorProbeIfRequested];
        return;
    }
#else
    if (!dev) { _guide.text=@"Metal is unavailable on this device."; return; }
#endif
    _queue=[dev newCommandQueue];
    if (_showScene) {
        NSURL *libURL=[NSBundle.mainBundle URLForResource:@"RSXScene" withExtension:@"metallib"];
        NSError *error=nil;
        id<MTLLibrary> sceneLib=libURL ? [dev newLibraryWithURL:libURL error:&error] : nil;
        if (sceneLib) {
            MTLRenderPipelineDescriptor *pipeline=[MTLRenderPipelineDescriptor new];
            pipeline.vertexFunction=[sceneLib newFunctionWithName:@"hb_scene_vertex"];
            pipeline.fragmentFunction=[sceneLib newFunctionWithName:@"hb_scene_fragment"];
            pipeline.colorAttachments[0].pixelFormat=MTLPixelFormatBGRA8Unorm;
            pipeline.depthAttachmentPixelFormat=MTLPixelFormatDepth32Float;
            _scenePipeline=[dev newRenderPipelineStateWithDescriptor:pipeline error:&error];
            MTLTextureDescriptor *depth=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                width:HB_WIDTH height:HB_HEIGHT mipmapped:NO];
            depth.storageMode=MTLStorageModePrivate;depth.usage=MTLTextureUsageRenderTarget;
            _sceneDepth=[dev newTextureWithDescriptor:depth];
            MTLDepthStencilDescriptor *state=[MTLDepthStencilDescriptor new];
            state.depthCompareFunction=MTLCompareFunctionAlways;
            _depthOff=[dev newDepthStencilStateWithDescriptor:state];
            state.depthCompareFunction=MTLCompareFunctionLess;
            _lessRead=[dev newDepthStencilStateWithDescriptor:state];
            state.depthWriteEnabled=YES;
            _lessWrite=[dev newDepthStencilStateWithDescriptor:state];
        }
        _guide.text=_scenePipeline ? @"Guest triangles drawn with Metal. Drag to pan."
            : [@"Scene pipeline unavailable: " stringByAppendingString:error.localizedDescription ?: @"no compiled Metal library"];
    }
    _canvas=[[TouchCanvas alloc] initWithFrame:CGRectZero device:dev];
    _canvas.colorPixelFormat=MTLPixelFormatBGRA8Unorm;
    if (_alphaDemo) {
        CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        if (space) {
            ((CAMetalLayer *)_canvas.layer).colorspace=space;
            CGColorSpaceRelease(space);
        }
    }
    _canvas.framebufferOnly=NO; /* blit into a drawable; no runtime shader compilation */
    _canvas.autoResizeDrawable=NO; _canvas.drawableSize=CGSizeMake(HB_WIDTH,HB_HEIGHT);
    _canvas.layer.magnificationFilter=kCAFilterNearest;
    _canvas.preferredFramesPerSecond=30; _canvas.delegate=self;
#if HB_FRAME_TIMING
    _canvas.userInteractionEnabled=NO;
    _guide.text=@"Timing the original indexed scene. Leave the app active.";
#endif
    [self.view addSubview:_canvas];
    __weak HomebrewScreen *weakSelf=self;
    _canvas.onTouch=^(CGPoint pt,BOOL began){ [weakSelf touch:pt began:began]; };
    NSNotificationCenter *n=NSNotificationCenter.defaultCenter;
    [n addObserver:self selector:@selector(suspend:) name:UIApplicationWillResignActiveNotification object:nil];
    [n addObserver:self selector:@selector(resume:) name:UIApplicationDidBecomeActiveNotification object:nil];
    [self startFixtureIfPresent];
#if TARGET_OS_SIMULATOR
    [self activateSimulatorProbeIfRequested];
#endif
}

- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    CGRect safe=UIEdgeInsetsInsetRect(self.view.bounds,self.view.safeAreaInsets);
    CGFloat w=MAX(0,safe.size.width-24), h=MAX(0,safe.size.height-108);
    CGFloat scale=MIN(w/HB_WIDTH,h/HB_HEIGHT);
    CGSize sz=CGSizeMake(floor(scale*HB_WIDTH),floor(scale*HB_HEIGHT));
    _status.frame=CGRectMake(CGRectGetMinX(safe)+8,CGRectGetMinY(safe)+2,safe.size.width-16,40);
    _guide.frame=CGRectMake(CGRectGetMinX(safe)+8,CGRectGetMaxY(safe)-62,safe.size.width-16,60);
    CGRect area=CGRectMake(floor(CGRectGetMidX(safe)-sz.width/2),floor(CGRectGetMinY(safe)+44+(h-sz.height)/2),sz.width,sz.height);
    _canvas.frame=area;
#if TARGET_OS_SIMULATOR
    _softwareCanvas.frame=area;
#endif
}

- (void)startFixtureIfPresent {
    if (!_spuTextureDemo && !_alphaDemo) return;
    [self advanceFixture];
#if TARGET_OS_SIMULATOR
    if (_spuTextureProbe && !_spuTextureFailed) {
        __weak HomebrewScreen *weakSelf=self;
        _spuTextureTimer=[NSTimer scheduledTimerWithTimeInterval:.05 repeats:YES block:^(NSTimer *timer){
            HomebrewScreen *screen=weakSelf;
            if (!screen) { [timer invalidate];return; }
            [screen advanceFixture];
        }];
    }
#endif
}

- (void)advanceFixture {
    const unsigned frames=_alphaDemo ? HB_ALPHA_FRAMES : HB_SPU_TEXTURE_STEPS;
    if ((!_spuTextureDemo && !_alphaDemo) || _spuTextureFailed || _spuTextureStep>frames) return;
    const unsigned step=_spuTextureStep+1;
    NSString *label=_alphaDemo ? @"ALPHA CUTOUT" : (_spuTextureMailbox ? @"SPU MAILBOX" : @"SPU TEXTURE");
#if TARGET_OS_SIMULATOR
    NSString *dir=NSTemporaryDirectory();
    NSString *prefix=_alphaDemo ? @"hb-alpha" : @"hb-spu-texture";
    if (_spuTextureProbe && step>1 && ![NSFileManager.defaultManager fileExistsAtPath:
                       [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%@-step-%u",prefix,step]]]) return;
#endif
    _scanout=(HBScanout){0};
    const BOOL ok=_alphaDemo ? hb_alpha_step(&_machine,step,&_result,&_scanout)
                             : hb_spu_texture_step(&_machine,step,&_result,&_scanout);
    _spuTextureStep=step; _spuTextureFailed=!ok;
    if (!ok) {
        _scanout=(HBScanout){0};
        _status.text=[NSString stringWithFormat:@"%@ · stopped at step %u",label,step];
        _guide.text=@"The original guest did not produce its expected scanout.";
    } else if (step>frames) {
        _status.text=[NSString stringWithFormat:@"%@ · guest exit 42",label];
        _guide.text=@"Original homebrew sequence completed.";
    } else {
        _status.text=[NSString stringWithFormat:@"%@ · frame %u of %u",label,step,frames];
        _guide.text=step<frames ? @"Tap the framebuffer for the next frame."
                                : @"Tap the framebuffer to verify guest completion.";
    }
#if TARGET_OS_SIMULATOR
    [self refreshSoftwareCanvas];
    if (_spuTextureProbe && !_alphaDemo) {
        NSDictionary *proof=@{
            @"profile":(_spuTextureMailbox ? @"original-psl1ght-spu-mailbox-texture" : @"original-psl1ght-spu-indexed-texture"),
            @"environment":@"iOS Simulator",@"renderer":(_softwareCanvas ? @"UIKit" : @"Metal"),
            @"app_pid":@(NSProcessInfo.processInfo.processIdentifier),@"step":@(step),
            @"ok":@((BOOL)ok),@"result":@(_result),@"failure":@(_machine.failure),
            @"guest_open":@((BOOL)(_machine.guest.opened!=0)),@"scanout_valid":@((BOOL)_scanout.valid),
            @"id":@(_scanout.id),@"flips":@(_machine.queue.flips),@"drains":@(_machine.queue.drains),
            @"texture_draws":@(_machine.queue.texture_draws),@"texture_samples":@(_machine.queue.texture_samples),
            @"pack_bytes":@(_texturePack.length),@"worker_bytes":@(_textureWorker.length)
        };
        NSData *json=[NSJSONSerialization dataWithJSONObject:proof options:0 error:nil];
        [json writeToFile:[dir stringByAppendingPathComponent:[NSString stringWithFormat:@"hb-spu-texture-proof-%u.json",step]] atomically:YES];
    }
#endif
    if (_alphaDemo) {
        BOOL save;
#if TARGET_OS_SIMULATOR
        save=_spuTextureProbe;
        NSString *environment=@"iPhone Simulator";
        NSString *renderer=_softwareCanvas ? @"UIKit" : @"Metal";
#else
        save=YES;
        NSString *environment=UI_USER_INTERFACE_IDIOM()==UIUserInterfaceIdiomPhone ? @"physical iPhone" : @"physical iPad";
        NSString *renderer=@"Metal";
#endif
        if (save) {
            BOOL stored=YES;
            if (_scanout.valid) {
                uint8_t bytes[HB_ALPHA_ARGB_BYTES];
                NSString *path=[_alphaEvidenceDir stringByAppendingPathComponent:
                    [NSString stringWithFormat:@"hb-alpha-frame-%u.argb",step]];
                stored=hb_alpha_argb(&_scanout,bytes,sizeof bytes) &&
                    [[NSData dataWithBytes:bytes length:sizeof bytes] writeToFile:path atomically:YES];
            }
            NSDictionary *proof=@{
                @"environment":environment,@"renderer":renderer,@"run_id":_alphaRun,@"guest_sha256":_alphaGuestHash,
                @"app_pid":@(NSProcessInfo.processInfo.processIdentifier),@"step":@(step),@"ok":@((BOOL)(ok && stored)),
                @"result":@(_result),@"failure":@(_machine.failure),@"guest_open":@((BOOL)(_machine.guest.opened!=0)),
                @"scanout_valid":@((BOOL)_scanout.valid),@"id":@(_scanout.id),@"flips":@(_machine.queue.flips),
                @"drains":@(_machine.queue.drains),@"texture_samples":@(_machine.queue.texture_samples),
                @"surface_fragments":@(_machine.queue.surface_fragments),@"alpha_rejected":@(_machine.queue.alpha_rejected)
            };
            NSData *json=[NSJSONSerialization dataWithJSONObject:proof options:0 error:NULL];
            NSString *path=[_alphaEvidenceDir stringByAppendingPathComponent:
                [NSString stringWithFormat:@"hb-alpha-proof-%u.json",step]];
            if (!stored || ![json writeToFile:path atomically:YES]) {
                _spuTextureFailed=YES;
                _guide.text=@"Could not save the original scanout evidence.";
            }
        }
    }
#if TARGET_OS_SIMULATOR
    if (_spuTextureFailed || step>frames) [_spuTextureTimer invalidate];
#endif
}

#if TARGET_OS_SIMULATOR
- (void)activateSimulatorProbeIfRequested {
    NSArray<NSString *> *args=NSProcessInfo.processInfo.arguments;
    if (_isMarkerProbe) {
        [self advanceMarkerProbe];
        if (_softwareCanvas) {
            __weak HomebrewScreen *weakSelf=self;
            _markerTimer=[NSTimer scheduledTimerWithTimeInterval:.05 repeats:YES block:^(NSTimer *timer){
                HomebrewScreen *screen=weakSelf;
                if (!screen) { [timer invalidate];return; }
                [screen advanceMarkerProbe];
            }];
        }
        return;
    }
    if ([args containsObject:@"--hb-scene-sequence"]) {
        hb_touch(&_pointer,.05f,.5f);
        [self runGuestActivated:NO];
        _sequenceLeft=_isScanoutProbe ? _machine.queue.flips : _result;
        _sequenceLeftPadX=_machine.pad.port0.last.left_x;
        if (!_isDepthProbe && !_isScanoutProbe) {
            NSDictionary *inputProof=@{@"app_pid":@(NSProcessInfo.processInfo.processIdentifier),
                @"guest_frame":@(_result),@"public_gcm":@(_machine.queue.gcm),
                @"guest_reported":@((BOOL)_machine.pad.port0.reported),@"left_report_axis":@(_sequenceLeftPadX)};
            NSData *json=[NSJSONSerialization dataWithJSONObject:inputProof options:0 error:NULL];
            [json writeToFile:[NSTemporaryDirectory() stringByAppendingPathComponent:@"hb-scene-left-input.json"] atomically:YES];
        }
        _firstDisplayID=_scanout.id;
        _sceneMarker=[NSTemporaryDirectory() stringByAppendingPathComponent:(_isScanoutProbe ? @"hb-scanout-step-2" : @"hb-scene-pan-right")];
    }
    if ([args containsObject:@"--hb-scene-left"] || [args containsObject:@"--hb-scene-right"]) {
        hb_touch(&_pointer,[args containsObject:@"--hb-scene-right"]?.95f:.05f,.5f);
        [self runGuestActivated:NO];
    }
    if ([args containsObject:@"--hb-smoke-probe"]) {
        hb_touch(&_pointer,.5f,.43f);
        [self runGuestActivated:YES];
    }
}
/* Marker smoke input enters the same quantization and native bridge as the
 * normal app. Numbered files come only from a local simulator harness. */
- (void)advanceMarkerProbe {
    if (!_isMarkerProbe || _markerStep>HB_MARKER_STEPS) return;
    const unsigned step=_markerStep+1;
    NSString *dir=NSTemporaryDirectory();
    if (step>1 && ![NSFileManager.defaultManager fileExistsAtPath:
                     [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"hb-marker-step-%u",step]]]) return;
    float x=.5f,y=.5f;bool pressed=false;
    (void)hb_marker_probe_input(_markerStep,&x,&y,&pressed);
    hb_touch(&_pointer,x,y);
    const uint32_t input=hb_guest_input(_pointer.x,_pointer.y,pressed);
    [self runGuestInput:input];
    NSDictionary *proof=@{
        @"environment":@"iOS Simulator",@"renderer":(_softwareCanvas ? @"UIKit" : @"Metal"),
        @"app_pid":@(NSProcessInfo.processInfo.processIdentifier),@"step":@(step),
        @"input":@(input),@"result":@(_result),@"failure":@(_machine.failure),
        @"guest_open":@(_machine.guest.opened!=0),@"scanout_valid":@(_scanout.valid),
        @"id":@(_scanout.id),@"flips":@(_machine.queue.flips),@"drains":@(_machine.queue.drains),
        @"clears":@(_machine.queue.surface_clears),@"clear_pixels":@(_machine.queue.surface_clear_pixels),
        @"flip_pending":@(_machine.queue.flip_pending),@"flip_status_reads":@(_machine.queue.flip_status_reads),
        @"flip_status_resets":@(_machine.queue.flip_status_resets),
        @"queue_get":@(_machine.queue.get),@"palette_bytes":@(_bundleMarker.length)
    };
    NSData *data=[NSJSONSerialization dataWithJSONObject:proof options:0 error:nil];
    [data writeToFile:[dir stringByAppendingPathComponent:[NSString stringWithFormat:@"hb-marker-proof-%u.json",step]] atomically:YES];
    _markerStep=step;
    if (_markerStep>HB_MARKER_STEPS) [_markerTimer invalidate];
}
- (void)simulatorTap:(UITapGestureRecognizer *)gesture {
    CGSize sz=_softwareCanvas.bounds.size;
    if (sz.width<=0 || sz.height<=0) return;
    CGPoint p=[gesture locationInView:_softwareCanvas];
    [self touch:CGPointMake(p.x/sz.width,p.y/sz.height) began:YES];
}
- (void)refreshSoftwareCanvas {
    if (!_softwareCanvas) return;
    NSMutableData *data=[NSMutableData dataWithLength:HB_WIDTH*HB_HEIGHT*4];
    BOOL ok=_scanout.valid ? (_alphaDemo ? hb_alpha_preview(&_scanout,data.mutableBytes,data.length)
                        : hb_scanout_bgra(_scanout.argb,HB_SCAN_W*HB_SCAN_H,data.mutableBytes,data.length))
              : _showMenu ? hb_menu_frame(&_menu,_clearARGB,data.mutableBytes,data.length)
                          : hb_frame(&_pointer,_result,data.mutableBytes,data.length);
    if (!ok) return;
    CGDataProviderRef provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    CGColorSpaceRef space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (provider && space) {
        CGImageRef frame=CGImageCreate(HB_WIDTH,HB_HEIGHT,8,32,HB_WIDTH*4,space,
            kCGBitmapByteOrder32Little|kCGImageAlphaPremultipliedFirst,provider,NULL,false,kCGRenderingIntentDefault);
        if (frame) { _softwareCanvas.image=[UIImage imageWithCGImage:frame]; CGImageRelease(frame); }
    }
    if (provider) CGDataProviderRelease(provider);
    if (space) CGColorSpaceRelease(space);
}
#endif
- (void)touch:(CGPoint)pt began:(BOOL)began {
    if (_spuTextureDemo || _alphaDemo) {
#if TARGET_OS_SIMULATOR
        if (_spuTextureProbe) return;
#endif
        if (began) [self advanceFixture];
        return;
    }
    if (!_physicalConnected) _usePhysicalPad=NO; /* Touch opts back into the virtual port. */
    hb_touch(&_pointer,(float)pt.x,(float)pt.y);
    [self runGuestActivated:began];
}
- (void)runGuestActivated:(BOOL)activated {
    if (_spuTextureDemo || _alphaDemo || (_vmxFrameDemo && _scanout.valid)) return;
#if TARGET_OS_SIMULATOR
    /* Hold the actual current guest buffer until its numbered marker exists.
     * Each marker advances at most one public flip in this process. */
    if(_padAVProbe || _isMarkerProbe || (_isScanoutProbe && _scanout.valid && !_advanceScanout))return;
#endif
    [self runGuestInput:hb_guest_input(_pointer.x,_pointer.y,activated)];
}
- (void)runGuestInput:(uint32_t)input {
    BOOL usePhysical=_usePhysicalPad && !_bundleMarker;
#if TARGET_OS_SIMULATOR
    HBSceneInputRoute route=hb_scene_input_route(_sceneInputPhase,input,usePhysical);
    input=route.input; usePhysical=route.physical;
#endif
    BOOL activated=(input>>24)!=0;
    const HbPadSample *pad=usePhysical && _physicalConnected ? &_physicalSample : NULL;
    uint64_t padKey=usePhysical ? UINT64_C(1)<<48 : 0;
    if (pad) padKey|=(UINT64_C(1)<<49)|((uint64_t)pad->digital1<<40)|((uint64_t)pad->digital2<<32)|
        ((uint64_t)pad->right_x<<24)|((uint64_t)pad->right_y<<16)|((uint64_t)pad->left_x<<8)|pad->left_y;
    if (_ranInput && !activated && _lastInput==input && _lastPadKey==padKey && !_machine.guest.opened) return;
    _ranInput=YES; _lastInput=input&UINT32_C(0x0000ffff); _lastPadKey=padKey;
    HBGuestEffects effects={0};
#if HB_FRAME_TIMING
    const CFTimeInterval guestStart=_timingMeasuring ? CACurrentMediaTime() : 0;
#endif
    int rc=usePhysical ? hb_machine_frame_with_pad(&_machine,10000,input,pad,&_result,&effects)
                       : hb_machine_frame(&_machine,10000,input,&_result,&effects);
#if HB_FRAME_TIMING
    if (_timingMeasuring) _timingGuest=CACurrentMediaTime()-guestStart;
#endif
    _status.text=rc==PPU_OK ? [NSString stringWithFormat:@"Homebrew AOT · guest result %llu",(unsigned long long)_result]
                           : [NSString stringWithFormat:@"Homebrew AOT · guest stopped (%d)",rc];
    if (rc!=PPU_OK) return;
    if (effects.has_clear) _clearARGB=effects.argb;
    _showMenu=effects.has_menu;
    _showScene=effects.has_scene;
    _scanout=effects.scanout;
    if(_scanout.valid){
        _status.text=[NSString stringWithFormat:@"GCM SCANOUT · guest buffer %u",(unsigned)_scanout.id];
        if (!_bundleMarker) _guide.text=@"Original guest-written local framebuffer.";
    }
    if (_showScene) {
        _scene=effects.scene;
        _status.text=_isDepthProbe ? (_scene.depth_test ? @"DEPTH TEST · LESS enabled" : @"DEPTH TEST · disabled")
            : [NSString stringWithFormat:@"CELL VALLEY · %u guest triangles",_scene.count/3];
    }
    if (_showMenu) hb_menu_update(&_menu,effects.menu_row,effects.menu_activated,_result==42);
    if (effects.wants_tone) [self playTone];
    if (effects.pcm.contributions) [self playGuestPCM:&effects.pcm];
#if TARGET_OS_SIMULATOR
    [self refreshSoftwareCanvas];
#endif
}
- (void)dealloc {
#if TARGET_OS_SIMULATOR
    [_markerTimer invalidate]; [_spuTextureTimer invalidate];
#endif
    hb_machine_reset(&_machine);
#if HB_SAVE_PROBE
    hb_save_close(_saveDirectory);
#endif
}
- (void)suspend:(NSNotification *)unused {
#if HB_FRAME_TIMING
    if (_frameTiming.count<HB_TIMING_FRAMES) _frameTiming=(HBFrameTiming){0};
#endif
    _canvas.paused=YES; _last=0; [_player stop]; [_pcmPlayer stop]; [_engine pause];
}
- (void)resume:(NSNotification *)unused { _canvas.paused=NO; _last=0; }
- (BOOL)ensureAudio {
    if (!_engine) {
        AVAudioFormat *tone=[[AVAudioFormat alloc] initStandardFormatWithSampleRate:HB_TONE_RATE channels:1];
        _pcmFormat=[[AVAudioFormat alloc] initStandardFormatWithSampleRate:HB_AUDIO_RATE channels:HB_AUDIO_CHANNELS];
        if (!tone || !_pcmFormat) return NO;
        _engine=[AVAudioEngine new]; _player=[AVAudioPlayerNode new]; _pcmPlayer=[AVAudioPlayerNode new];
        [_engine attachNode:_player]; [_engine attachNode:_pcmPlayer];
        [_engine connect:_player to:_engine.mainMixerNode format:tone];
        [_engine connect:_pcmPlayer to:_engine.mainMixerNode format:_pcmFormat];
        _beep=[[AVAudioPCMBuffer alloc] initWithPCMFormat:tone frameCapacity:HB_TONE_SAMPLES];
        if (_beep.floatChannelData && hb_tone(_beep.floatChannelData[0],_beep.frameCapacity))
            _beep.frameLength=HB_TONE_SAMPLES;
    }
    if (!_engine.isRunning) {
        NSError *err=nil;
        if (![[AVAudioSession sharedInstance] setCategory:AVAudioSessionCategoryAmbient error:&err] ||
            ![[AVAudioSession sharedInstance] setActive:YES error:&err] ||
            ![_engine startAndReturnError:&err]) {
            _guide.text=[@"Audio unavailable: " stringByAppendingString:err.localizedDescription ?: @"unknown error"];
            return NO;
        }
    }
    return YES;
}
- (void)playTone {
    if (![self ensureAudio] || !_beep.frameLength) return;
    [_player stop]; [_player scheduleBuffer:_beep completionHandler:nil]; [_player play];
}
- (BOOL)playGuestPCM:(const HbAudioBlock *)pcm {
    if (![self ensureAudio]) return NO;
    AVAudioPCMBuffer *buffer=[[AVAudioPCMBuffer alloc] initWithPCMFormat:_pcmFormat frameCapacity:HB_AUDIO_FRAMES];
    float *const *channels=buffer.floatChannelData;
    if (!channels || !hb_audio_planar(pcm,channels[0],channels[1],buffer.frameCapacity)) return NO;
    buffer.frameLength=HB_AUDIO_FRAMES;
    /* Bounded short-block playback, not a physical CellAudio clock or stream. */
    [_pcmPlayer stop]; [_pcmPlayer scheduleBuffer:buffer completionHandler:nil]; [_pcmPlayer play];
    return YES;
}

#if TARGET_OS_SIMULATOR
- (void)advancePadAVProbe {
    if (!_padAVProbe || _padAVFailed || !_padAVHash || _padAVStep>=HB_PAD_AV_EXIT_STEP) return;
    const unsigned step=_padAVStep+1;
    NSString *dir=NSTemporaryDirectory();
    if (step>1 && ![NSFileManager.defaultManager fileExistsAtPath:
            [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"hb-pad-av-step-%u",step]]]) return;
    HbPadSample pad;
    const bool connected=hb_pad_av_input(step,&pad);
    HBGuestEffects effects={0};
    const int rc=hb_machine_frame_with_pad(&_machine,15000,0,connected?&pad:NULL,&_result,&effects);
    const BOOL done=step==HB_PAD_AV_EXIT_STEP;
    const BOOL clean=!effects.has_menu && !effects.has_clear && !effects.has_scene && !effects.wants_tone;
    uint8_t packet[HB_PAD_AV_PACKET_BYTES];
    const size_t bytes=done ? 0 : hb_pad_av_packet(&effects,packet,sizeof packet);
    BOOL ok=rc==PPU_OK && clean &&
         (done ? (_result==42 && !_machine.guest.opened && !effects.scanout.valid && !effects.pcm.contributions)
               : (!_result && _machine.guest.opened && _machine.queue.flips==step && bytes));
    BOOL scheduled=NO;
    if (ok && !done) {
        NSString *name=[NSString stringWithFormat:@"hb-pad-av-frame-%u.bin",step];
        ok=[[NSData dataWithBytes:packet length:bytes] writeToFile:[dir stringByAppendingPathComponent:name]
                                                       atomically:YES];
        if (ok && effects.pcm.contributions) scheduled=[self playGuestPCM:&effects.pcm];
    }
    _padAVStep=step; _padAVFailed=!ok;
    _status.text=ok ? (done ? @"PAD A/V · guest exit 42" : [NSString stringWithFormat:@"PAD A/V · frame %u",step])
                    : [NSString stringWithFormat:@"PAD A/V · stopped at step %u",step];
    if (ok && !done) _scanout=effects.scanout;
    NSDictionary *proof=@{
        @"environment":@"iOS Simulator",@"renderer":@"Metal",@"input":@"scripted-project-fixture",
        @"guest_sha256":_padAVHash,@"app_pid":@(NSProcessInfo.processInfo.processIdentifier),
        @"step":@(step),@"ok":@((BOOL)ok),@"rc":@(rc),@"result":@(_result),
        @"flips":@(_machine.queue.flips),@"guest_open":@((BOOL)(_machine.guest.opened!=0)),
        @"scanout_valid":@((BOOL)effects.scanout.valid),@"id":@(effects.scanout.id),
        @"pcm_blocks":@(effects.pcm.contributions),@"audio_scheduled":@((BOOL)scheduled)
    };
    NSData *json=[NSJSONSerialization dataWithJSONObject:proof options:0 error:nil];
    [json writeToFile:[dir stringByAppendingPathComponent:[NSString stringWithFormat:@"hb-pad-av-proof-%u.json",step]]
           atomically:YES];
}
#endif

#if HB_FRAME_TIMING
static NSDictionary *timing_ms(HBTimingStats s) {
    return @{@"p50":@(s.p50),@"p95":@(s.p95),@"max":@(s.max)};
}

- (void)profileSceneInView:(MTKView *)view start:(CFTimeInterval)start {
    /* This branch is not linked by a normal build. The same AOT bridge and
     * scene draw path both run, with fixed alternating pad coordinates. */
    const BOOL active=_frameTiming.count<HB_TIMING_FRAMES;
    const uint64_t prior=_result;
    _timingMeasuring=active;
    _timingGuest=0;
    [self runGuestInput:hb_guest_input(prior&1 ? .95f : .05f,.5f,false)];
    _timingMeasuring=NO;
    id<CAMetalDrawable> drawable=view.currentDrawable;
    const BOOL submitted=drawable && _queue && drawable.texture.width==HB_WIDTH &&
        drawable.texture.height==HB_HEIGHT && _showScene && _result==prior+1 &&
        _scene.count==207 && _machine.failure==PPU_OK &&
        [self drawSceneInView:view drawable:drawable];
    if (!active || !hb_frame_timing_add(&_frameTiming,start,_timingGuest,
                         submitted ? CACurrentMediaTime()-start : 0,submitted)) return;

    HBTimingSummary summary;
    if (!hb_frame_timing_summary(&_frameTiming,&summary)) return;
    NSURL *manifestURL=[NSBundle.mainBundle URLForResource:@"frame-timing-identity" withExtension:@"json"];
    NSData *manifest=manifestURL ? [NSData dataWithContentsOfURL:manifestURL] : nil;
    id identity=manifest ? [NSJSONSerialization JSONObjectWithData:manifest options:0 error:NULL] : nil;
    if (![identity isKindOfClass:NSDictionary.class]) {
        _guide.text=@"Timing identity missing; no report exported.";
        return;
    }
#if TARGET_OS_SIMULATOR
    NSString *environment=@"iPhone Simulator";
#else
    NSString *environment=@"iPhoneOS";
#endif
    NSDictionary *report=@{@"identity":identity,@"environment":environment,
        @"app_pid":@(NSProcessInfo.processInfo.processIdentifier),
        @"ios_version":UIDevice.currentDevice.systemVersion,@"clock":@"CACurrentMediaTime",
        @"preferred_fps":@(view.preferredFramesPerSecond),@"width":@(HB_WIDTH),@"height":@(HB_HEIGHT),
        @"warmup":@(HB_TIMING_WARMUP),@"frames":@(summary.frames),@"submitted":@(summary.submitted),
        @"not_submitted":@(summary.missed),@"callback_interval_ms":timing_ms(summary.interval),
        @"guest_step_elapsed_ms":summary.submitted ? (id)timing_ms(summary.guest) : NSNull.null,
        @"draw_to_submit_elapsed_ms":summary.submitted ? (id)timing_ms(summary.submit) : NSNull.null};
    NSData *data=[NSJSONSerialization dataWithJSONObject:report
                       options:NSJSONWritingPrettyPrinted|NSJSONWritingSortedKeys error:NULL];
    NSURL *documents=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory
                                                          inDomains:NSUserDomainMask].firstObject;
    NSString *name=[NSString stringWithFormat:@"FrameTiming-%@.json",NSUUID.UUID.UUIDString];
    NSURL *destination=[documents URLByAppendingPathComponent:name];
    const BOOL saved=destination && [data writeToURL:destination options:NSDataWritingAtomic error:NULL];
    _guide.text=saved ? [NSString stringWithFormat:@"Timing saved (%u submitted).",summary.submitted]
                      : @"Could not export timing report.";
}
#endif
- (void)mtkView:(MTKView *)view drawableSizeWillChange:(CGSize)size {}
- (void)drawInMTKView:(MTKView *)view {
    CFTimeInterval now=CACurrentMediaTime();
#if HB_FRAME_TIMING
    [self profileSceneInView:view start:now];
#else
    float dt=_last?(float)(now-_last):0; _last=now;
    GCExtendedGamepad *pad=nil;
    for (GCController *gc in GCController.controllers) if ((pad=gc.extendedGamepad)) break;
    _physicalConnected=pad!=nil;
    if (pad) {
        _usePhysicalPad=YES;
        const uint8_t d1=(pad.dpad.left.isPressed?0x80:0)|(pad.dpad.down.isPressed?0x40:0)|
            (pad.dpad.right.isPressed?0x20:0)|(pad.dpad.up.isPressed?0x10:0);
        const uint8_t d2=(pad.buttonX.isPressed?0x80:0)|(pad.buttonA.isPressed?0x40:0)|
            (pad.buttonB.isPressed?0x20:0)|(pad.buttonY.isPressed?0x10:0)|
            (pad.rightShoulder.isPressed?0x08:0)|(pad.leftShoulder.isPressed?0x04:0)|
            (pad.rightTrigger.isPressed?0x02:0)|(pad.leftTrigger.isPressed?0x01:0);
        _physicalSample=hb_guest_gamepad(d1,d2,pad.leftThumbstick.xAxis.value,pad.leftThumbstick.yAxis.value,
                                        pad.rightThumbstick.xAxis.value,pad.rightThumbstick.yAxis.value);
    }
    BOOL activated=hb_pad(&_pointer,pad.leftThumbstick.xAxis.value,
        pad.leftThumbstick.yAxis.value,pad.buttonA.isPressed,dt);
#if TARGET_OS_SIMULATOR
    BOOL verifyPan=_sceneMarker && [NSFileManager.defaultManager fileExistsAtPath:_sceneMarker];
    _advanceScanout=_isScanoutProbe && verifyPan;
    if (verifyPan) {
        if (_sceneInputPhase==HB_SCENE_SCRIPT_LEFT) _sceneInputPhase=HB_SCENE_SCRIPT_RIGHT;
        hb_touch(&_pointer,.95f,.5f);
    }
#endif
    [self runGuestActivated:(_bundleMarker ? pad.buttonA.isPressed : activated)];
#if TARGET_OS_SIMULATOR
    if (_isMarkerProbe) [self advanceMarkerProbe];
    if (_padAVProbe) [self advancePadAVProbe];
    _advanceScanout=NO;
    if (verifyPan) {
        _sceneMarker=nil;
        NSString *proofName=@"hb-scene-proof.json";
        if(_isScanoutProbe){
            unsigned long long flips=(unsigned long long)_machine.queue.flips;
            proofName=[NSString stringWithFormat:@"hb-scanout-proof-%llu.json",flips];
            if(flips>=2 && flips<8 && _scanout.valid)
                _sceneMarker=[NSTemporaryDirectory() stringByAppendingPathComponent:
                    [NSString stringWithFormat:@"hb-scanout-step-%llu",flips+1]];
        }
        NSMutableDictionary *proof=[@{@"execution_environment":@"iOS Simulator",@"left_guest_frame":@(_sequenceLeft),@"right_guest_frame":@(_result),
                              @"left_report_axis":@(_sequenceLeftPadX),@"right_report_axis":@(_machine.pad.port0.last.left_x),
                              @"queue_drains":@(_machine.queue.drains),@"queue_wraps":@(_machine.queue.wraps),
                              @"array_frames":@(_machine.queue.array_frames),@"vertices_fetched":@(_machine.queue.vertices_fetched),
                              @"indexed_frames":@(_machine.queue.indexed_frames),@"indices_fetched":@(_machine.queue.indices_fetched),
                              @"first_display_id":@(_firstDisplayID),@"display_id":@(_scanout.id),
                              @"display_flips":@(_machine.queue.flips),@"scanout_valid":@(_scanout.valid),
                              @"display_pitch":@(_machine.queue.slots[_scanout.id].pitch),
                              @"surface_clears":@(_machine.queue.surface_clears),@"clear_pixels":@(_machine.queue.surface_clear_pixels),
                              @"surface_triangles":@(_machine.queue.surface_triangles),@"surface_fragments":@(_machine.queue.surface_fragments),
                              @"texture_draws":@(_machine.queue.texture_draws),@"local_texture_draws":@(_machine.queue.local_texture_draws),
                              @"texture_samples":@(_machine.queue.texture_samples),
                              @"public_gcm":@(_machine.queue.gcm),@"queue_get":@(_machine.queue.get),@"app_pid":@(NSProcessInfo.processInfo.processIdentifier)} mutableCopy];
        if(_isScanoutProbe) proof[@"original_elf_sha256"]=_scanoutGuestHash;
        NSData *data=[NSJSONSerialization dataWithJSONObject:proof options:0 error:nil];
        [data writeToFile:[NSTemporaryDirectory() stringByAppendingPathComponent:proofName] atomically:YES];
    }
#endif
    id<CAMetalDrawable> drawable=view.currentDrawable;
    if (!drawable || !_queue || drawable.texture.width!=HB_WIDTH || drawable.texture.height!=HB_HEIGHT) return;
    if (_showScene) {
        [self drawSceneInView:view drawable:drawable];
        return;
    }
    /* A staging buffer lives until the retained-reference command buffer completes. */
    const NSUInteger length=HB_WIDTH*HB_HEIGHT*4;
    id<MTLBuffer> stage=[view.device newBufferWithLength:length options:MTLResourceStorageModeShared];
    uint32_t argb=_clearARGB;
    if (!stage) return;
    BOOL rendered;
    if(_scanout.valid)
        rendered=_alphaDemo ? hb_alpha_preview(&_scanout,stage.contents,stage.length)
                            : hb_scanout_bgra(_scanout.argb,HB_SCAN_W*HB_SCAN_H,stage.contents,stage.length);
    else rendered=_showMenu ? hb_menu_frame(&_menu,argb,stage.contents,stage.length)
                           : hb_frame(&_pointer,_result,stage.contents,stage.length);
    if (!rendered) return;
    id<MTLCommandBuffer> cmd=[_queue commandBuffer];
    MTLRenderPassDescriptor *rp=[MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture=drawable.texture;
    rp.colorAttachments[0].loadAction=MTLLoadActionClear;
    rp.colorAttachments[0].storeAction=MTLStoreActionStore;
    rp.colorAttachments[0].clearColor=MTLClearColorMake(((argb>>16)&255)/255.,
        ((argb>>8)&255)/255.,(argb&255)/255.,(argb>>24)/255.);
    id<MTLRenderCommandEncoder> render=[cmd renderCommandEncoderWithDescriptor:rp]; [render endEncoding];
    id<MTLBlitCommandEncoder> blit=[cmd blitCommandEncoder];
    NSUInteger x=(_scanout.valid || _showMenu) ? 0 : (NSUInteger)(_pointer.x*(HB_WIDTH-1))/64*64;
    NSUInteger y=_scanout.valid ? 0 : _showMenu ? HB_MENU_TOP : (NSUInteger)(_pointer.y*(HB_HEIGHT-1))/16*16;
    NSUInteger width=(_scanout.valid || _showMenu) ? HB_WIDTH : 64;
    NSUInteger height=_scanout.valid ? HB_HEIGHT : _showMenu ? HB_HEIGHT-HB_MENU_TOP : 16;
    [blit copyFromBuffer:stage sourceOffset:(y*HB_WIDTH+x)*4 sourceBytesPerRow:HB_WIDTH*4
     sourceBytesPerImage:0 sourceSize:MTLSizeMake(width,height,1) toTexture:drawable.texture destinationSlice:0
        destinationLevel:0 destinationOrigin:MTLOriginMake(x,y,0)];
    [blit endEncoding]; [cmd presentDrawable:drawable]; [cmd commit];
#endif
}
- (BOOL)drawSceneInView:(MTKView *)view drawable:(id<CAMetalDrawable>)drawable {
    if (!_scenePipeline || !_scene.count || !_sceneDepth || !_depthOff || !_lessRead || !_lessWrite) return NO;
    id<MTLBuffer> buffer=[view.device newBufferWithLength:_scene.count*sizeof(HBMetalVertex)
        options:MTLResourceStorageModeShared];
    if (!buffer || !hb_scene_metal_vertices(&_scene,buffer.contents,_scene.count)) return NO;
    uint32_t argb=_clearARGB;
    id<MTLCommandBuffer> cmd=[_queue commandBuffer];
    MTLRenderPassDescriptor *pass=[MTLRenderPassDescriptor renderPassDescriptor];
    pass.colorAttachments[0].texture=drawable.texture;
    pass.colorAttachments[0].loadAction=MTLLoadActionClear;
    pass.colorAttachments[0].storeAction=MTLStoreActionStore;
    pass.colorAttachments[0].clearColor=MTLClearColorMake(((argb>>16)&255)/255.,
        ((argb>>8)&255)/255.,(argb&255)/255.,(argb>>24)/255.);
    pass.depthAttachment.texture=_sceneDepth;pass.depthAttachment.clearDepth=1.0;
    pass.depthAttachment.loadAction=MTLLoadActionClear;pass.depthAttachment.storeAction=MTLStoreActionDontCare;
    id<MTLRenderCommandEncoder> render=[cmd renderCommandEncoderWithDescriptor:pass];
    if (!cmd || !render) return NO;
    [render setRenderPipelineState:_scenePipeline];
    [render setDepthStencilState:_scene.depth_test ? (_scene.depth_write ? _lessWrite : _lessRead) : _depthOff];
    [render setCullMode:MTLCullModeNone];
    [render setVertexBuffer:buffer offset:0 atIndex:0];
    [render drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:_scene.count];
    [render endEncoding];
    [cmd presentDrawable:drawable];
    [cmd commit];
    return YES;
}

@end

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation AppDelegate
- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
    self.window=[[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    self.window.rootViewController=[HomebrewScreen new];
    [self.window makeKeyAndVisible];
    return YES;
}
@end
int main(int argc,char *argv[]) {
    @autoreleasepool { return UIApplicationMain(argc,argv,nil,NSStringFromClass(AppDelegate.class)); }
}
