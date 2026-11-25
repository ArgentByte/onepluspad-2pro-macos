// SPDX-License-Identifier: BSD-2-Clause-Patent
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#import <Metal/Metal.h>
#import <Security/Security.h>
#import <dlfcn.h>
#import <errno.h>
#import <mach-o/dyld.h>
#import <objc/runtime.h>
#import <spawn.h>
#import <sys/stat.h>
#import <sys/wait.h>
#import <unistd.h>

extern char **environ;
extern void reportRegistry(io_service_t service);

static const char *text(NSString *s) { return s.UTF8String ?: "(absent)"; }

static NSString *property(io_service_t service, CFStringRef key)
{
    id value = CFBridgingRelease(IORegistryEntryCreateCFProperty(service, key, NULL, 0));
    return [value isKindOfClass:NSString.class] ? value : nil;
}

static void matched(void *context, io_iterator_t iterator)
{
    io_service_t *found = context;
    io_service_t service;
    while ((service = IOIteratorNext(iterator))) {
        if (*found) IOObjectRelease(service);
        else *found = service;
    }
    if (*found) CFRunLoopStop(CFRunLoopGetCurrent());
}

static io_service_t accelerator(const char *phase)
{
    io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("AGXAccelerator"));
    fprintf(stderr, "METAL-PROBE %s pid=%d accelerator=%s\n", phase, getpid(), service ? "present" : "waiting");
    if (service) return service;
    IONotificationPortRef port = IONotificationPortCreate(kIOMainPortDefault);
    if (!port) return IO_OBJECT_NULL;
    CFRunLoopAddSource(CFRunLoopGetCurrent(), IONotificationPortGetRunLoopSource(port), kCFRunLoopDefaultMode);
    io_iterator_t iterator = IO_OBJECT_NULL;
    kern_return_t status = IOServiceAddMatchingNotification(port, kIOFirstMatchNotification,
        IOServiceMatching("AGXAccelerator"), matched, &service, &iterator);
    if (status == KERN_SUCCESS) {
        matched(&service, iterator);
        if (!service) CFRunLoopRun();
        IOObjectRelease(iterator);
    } else fprintf(stderr, "METAL-PROBE %s matching error=%#x\n", phase, status);
    IONotificationPortDestroy(port);
    return service;
}

static void drainUnused(void *context, io_iterator_t it)
{
    (void)context;
    io_service_t service;
    while ((service = IOIteratorNext(it))) IOObjectRelease(service);
}

static void interest(void *context, io_service_t service, natural_t type, void *argument)
{
    (void)context; (void)service; (void)type; (void)argument;
}

// Repeat the release framework's public IOKit query on an already-published device.
// Leave Metal's iterators and the process used for natural enumeration untouched.
static void checkDiscovery(io_service_t target, const char *domain)
{
    mach_port_t main = MACH_PORT_NULL;
    kern_return_t status = IOMainPort(MACH_PORT_NULL, &main);
    fprintf(stderr, "METAL-MATCH domain=%s pid=%d IOMainPort=%#x nullBootstrap=%s servicesUnavailable=%s\n",
            domain, getpid(), status, getenv("XPC_NULL_BOOTSTRAP") ?: "(unset)",
            getenv("XPC_SERVICES_UNAVAILABLE") ?: "(unset)");
    if (status != KERN_SUCCESS) return;
    IONotificationPortRef port = IONotificationPortCreate(main);
    if (!port) { fprintf(stderr, "METAL-MATCH domain=%s notification port unavailable\n", domain); return; }
    io_iterator_t it = IO_OBJECT_NULL;
    status = IOServiceAddMatchingNotification(port, kIOPublishNotification, IOServiceMatching("IOAccelerator"),
                                              drainUnused, NULL, &it);
    unsigned count = 0;
    bool same = false;
    if (status == KERN_SUCCESS) {
        io_service_t item;
        while ((item = IOIteratorNext(it))) {
            ++count;
            if (IOObjectIsEqualTo(item, target)) same = true;
            IOObjectRelease(item);
        }
        IOObjectRelease(it);
    }
    fprintf(stderr, "METAL-MATCH domain=%s IOServicePublish=%#x count=%u sameAccelerator=%d compatibility=%d\n",
            domain, status, count, same, IOObjectConformsTo(target, "IOServiceCompatibility"));
    io_object_t token = IO_OBJECT_NULL;
    status = IOServiceAddInterestNotification(port, target, kIOGeneralInterest, interest, NULL, &token);
    fprintf(stderr, "METAL-MATCH domain=%s generalInterest=%#x\n", domain, status);
    if (token) IOObjectRelease(token);
    IONotificationPortDestroy(port);
    // The same read-only path resolver used by this Metal build. A refusal is reported verbatim.
    NSString *name = property(target, CFSTR("MetalPluginName"));
    if (![name isEqualToString:@"NativeAdrenoMetal"]) return;
    typedef int (*FindBundle)(const char *, char *, size_t);
    FindBundle resolve = (FindBundle)dlsym(RTLD_DEFAULT, "gpu_bundle_find_trusted");
    if (!resolve) { fprintf(stderr, "METAL-MATCH domain=%s resolver unavailable: %s\n", domain, dlerror()); return; }
    char path[1024] = {};
    errno = 0;
    int rc = resolve(name.UTF8String, path, sizeof path);
    int saved = errno;
    fprintf(stderr, "METAL-MATCH domain=%s bundleLookup=%d errno=%d path=%s\n", domain, rc, saved,
            rc == 0 ? path : "(none)");
}

static void imageAdded(const struct mach_header *image, intptr_t slide)
{
    (void)slide;
    Dl_info info;
    if (dladdr(image, &info) && info.dli_fname &&
        (strstr(info.dli_fname, ".bundle/") || strstr(info.dli_fname, "libvulkan_freedreno") ||
         strstr(info.dli_fname, "IOGPU.framework")))
        fprintf(stderr, "METAL-PROBE framework loaded=%s\n", info.dli_fname);
}

@protocol AcceleratorPort
- (mach_port_t)acceleratorPort;
@end

static void describeDevices(NSArray<id<MTLDevice>> *devices)
{
    for (id<MTLDevice> device in devices) {
        @try {
            BOOL hasPort = [device respondsToSelector:@selector(acceleratorPort)];
            mach_port_t port = hasPort ? [(id<AcceleratorPort>)device acceleratorPort] : MACH_PORT_NULL;
            fprintf(stderr, "METAL-PROBE device name=%s class=%s registry=%#llx acceleratorPort=%#x hasPort=%d\n",
                    text(device.name), object_getClassName(device), (unsigned long long)device.registryID, port, hasPort);
            fprintf(stderr, "METAL-PROBE device headless=%d lowPower=%d removable=%d\n",
                    device.headless, device.lowPower, device.removable);
        } @catch (NSException *e) { fprintf(stderr, "METAL-PROBE device exception=%s\n", text(e.description)); }
    }
}

static void enumerate(const char *domain)
{
    _dyld_register_func_for_add_image(imageAdded);
    dispatch_semaphore_t added = dispatch_semaphore_create(0);
    id<NSObject> observer = nil;
    fprintf(stderr, "METAL-PROBE framework begin MTLCopyAllDevicesWithObserver\n");
    NSArray *initial = MTLCopyAllDevicesWithObserver(&observer, ^(id<MTLDevice> device, MTLDeviceNotificationName event) {
        (void)device;
        fprintf(stderr, "METAL-PROBE framework notification=%s\n", text(event));
        if ([event isEqual:MTLDeviceWasAddedNotification]) dispatch_semaphore_signal(added);
    });
    fprintf(stderr, "METAL-PROBE framework initial=%lu domain=%s\n", (unsigned long)initial.count, domain);
    NSArray *devices = MTLCopyAllDevices();
    fprintf(stderr, "METAL-PROBE MTLCopyAllDevices count=%lu domain=%s\n", (unsigned long)devices.count, domain);
    if (!initial.count && !devices.count) {
        // SkyLight gives service publication and Metal's device-added callback 30 seconds.
        long timeout = dispatch_semaphore_wait(added, dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_SEC));
        devices = MTLCopyAllDevices();
        fprintf(stderr, "METAL-PROBE framework after_wait=%lu timedOut=%d domain=%s\n", (unsigned long)devices.count, timeout != 0, domain);
    }
    describeDevices(devices.count ? devices : initial);
    if (observer) MTLRemoveDeviceObserver(observer);
}

static void signing(NSString *path)
{
    SecStaticCodeRef code = NULL;
    CFDictionaryRef info = NULL;
    OSStatus status = SecStaticCodeCreateWithPath((__bridge CFURLRef)[NSURL fileURLWithPath:path], kSecCSDefaultFlags, &code);
    if (status == errSecSuccess) status = SecCodeCopySigningInformation(code, kSecCSSigningInformation, &info);
    NSData *hash = ((__bridge NSDictionary *)info)[(__bridge NSString *)kSecCodeInfoUnique];
    NSMutableString *hex = [NSMutableString string];
    const uint8_t *bytes = hash.bytes;
    for (NSUInteger i = 0; i < hash.length; ++i) [hex appendFormat:@"%02x", (unsigned)bytes[i]];
    fprintf(stderr, "METAL-PROBE signing path=%s status=%d cdhash=%s\n", text(path), (int)status, text(hex));
    if (info) CFRelease(info);
    if (code) CFRelease(code);
}

static void validateInstalledCode(NSString *kind, NSString *path)
{
    SecStaticCodeRef code = NULL;
    CFErrorRef details = NULL;
    OSStatus status = SecStaticCodeCreateWithPath((__bridge CFURLRef)[NSURL fileURLWithPath:path],
                                                  kSecCSDefaultFlags, &code);
    if (status == errSecSuccess) {
        status = SecStaticCodeCheckValidityWithErrors(code, kSecCSStrictValidate | kSecCSCheckNestedCode,
                                                      NULL, &details);
    }
    NSError *error = CFBridgingRelease(details);
    NSString *message = error.localizedDescription;
    if (!message && status != errSecSuccess) message = CFBridgingRelease(SecCopyErrorMessageString(status, NULL));
    fprintf(stderr, "METAL-PACKAGE kind=%s status=%d path=%s detail=%s\n",
            text(kind), (int)status, text(path), text(message ?: @"-"));
    if (code) CFRelease(code);
}

static void validateInstalledBundle(void)
{
    NSString *path = @"/Library/GPUBundles/NativeAdrenoMetal.bundle";
    fprintf(stderr, "METAL-PACKAGE begin domain=system\n");
    validateInstalledCode(@"bundle", path);
    NSString *binary = [NSBundle bundleWithPath:path].executablePath;
    if (binary) {
        validateInstalledCode(@"executable", binary);
        validateInstalledCode(@"turnip", [binary.stringByDeletingLastPathComponent
                                          stringByAppendingPathComponent:@"libvulkan_freedreno.dylib"]);
    } else fprintf(stderr, "METAL-PACKAGE executable missing from bundle\n");
}

static void load(NSString *path)
{
    fprintf(stderr, "METAL-PROBE dlopen begin path=%s\n", text(path));
    void *handle = dlopen(path.fileSystemRepresentation, RTLD_NOW | RTLD_LOCAL);
    const char *error = handle ? NULL : dlerror();
    fprintf(stderr, "METAL-PROBE dlopen %s path=%s%s%s\n", handle ? "ok" : "failed", text(path),
            handle ? "" : " error=", error ?: "");
    // The bundle's registered Objective-C classes stay in this diagnostic process.
}

static void inspect(io_service_t service)
{
    NSString *name = property(service, CFSTR("MetalPluginName"));
    NSString *driver = property(service, CFSTR("MetalPluginClassName"));
    uint64_t registry = 0;
    IORegistryEntryGetRegistryEntryID(service, &registry);
    io_string_t ioPath = {};
    IORegistryEntryGetPath(service, kIOServicePlane, ioPath);
    fprintf(stderr, "METAL-PROBE accelerator path=%s registry=%#llx IOAccelerator=%d MetalPluginName=%s MetalPluginClassName=%s\n",
            ioPath, (unsigned long long)registry, IOObjectConformsTo(service, "IOAccelerator"), text(name), text(driver));
    if (![name isEqualToString:@"NativeAdrenoMetal"]) {
        fprintf(stderr, "METAL-PROBE unexpected plugin name, skipping manual load\n");
        return;
    }
    for (NSString *dir in @[@"/Library/GPUBundles", @"/System/Library/Extensions"]) {
        NSString *path = [dir stringByAppendingPathComponent:[name stringByAppendingPathExtension:@"bundle"]];
        struct stat st;
        if (stat(path.fileSystemRepresentation, &st) < 0) {
            fprintf(stderr, "METAL-PROBE candidate path=%s errno=%d (%s)\n", text(path), errno, strerror(errno));
            continue;
        }
        fprintf(stderr, "METAL-PROBE candidate path=%s dir=%d uid=%u mode=%o\n", text(path), S_ISDIR(st.st_mode),
                st.st_uid, st.st_mode & 07777);
        NSBundle *bundle = [NSBundle bundleWithPath:path];
        NSDictionary *info = bundle.infoDictionary;
        fprintf(stderr, "METAL-PROBE Info id=%s type=%s executable=%s principal=%s\n", text(bundle.bundleIdentifier),
                text(info[@"CFBundlePackageType"]), text(bundle.executablePath), text(info[@"NSPrincipalClass"]));
        if (!bundle.executablePath) continue;
        NSString *turnip = [bundle.executablePath.stringByDeletingLastPathComponent stringByAppendingPathComponent:@"libvulkan_freedreno.dylib"];
        load(bundle.executablePath);
        NSError *error = nil;
        BOOL loaded = [bundle loadAndReturnError:&error];
        fprintf(stderr, "METAL-PROBE NSBundle load=%d path=%s error=%s\n", loaded, text(path), text(error.userInfo.description));
        Class cls = loaded && driver ? [bundle classNamed:driver] : Nil;
        Class base = NSClassFromString(@"IOGPUMetalDevice");
        Class metalBase = NSClassFromString(@"_MTLDevice");
        fprintf(stderr, "METAL-MATCH bundle _MTLDeviceSubclass=%d\n", cls && metalBase && [cls isSubclassOfClass:metalBase]);
        fprintf(stderr, "METAL-PROBE class=%s IOGPUMetalDeviceSubclass=%d initWithAcceleratorPort=%d classImage=%s\n",
                cls ? class_getName(cls) : "(absent)", cls && base && [cls isSubclassOfClass:base],
                cls && [cls instancesRespondToSelector:NSSelectorFromString(@"initWithAcceleratorPort:")],
                cls ? class_getImageName(cls) : "(absent)");
        load(turnip);
        signing(bundle.executablePath);
        signing(turnip);
    }
}

static pid_t spawnPhase(const char *program, const char *phase)
{
    char *const args[] = {(char *)program, (char *)phase, NULL};
    pid_t pid = -1;
    int err = posix_spawn(&pid, program, NULL, NULL, args, environ);
    if (err) fprintf(stderr, "METAL-PROBE spawn %s error=%s\n", phase, strerror(err));
    return err ? -1 : pid;
}

static void traceFramework(pid_t pid)
{
    // Record only this process's actual plugin lookups. Manual dlopen runs under a different PID.
    char command[120];
    snprintf(command, sizeof command, "/usr/bin/fs_usage -w -f filesys -t 75 %d", pid);
    FILE *trace = popen(command, "r");
    if (!trace) { fprintf(stderr, "METAL-PROBE fs_usage error=%s\n", strerror(errno)); return; }
    char *line = NULL;
    size_t size = 0;
    unsigned matches = 0;
    while (getline(&line, &size, trace) >= 0) {
        if (strstr(line, "/GPUBundles") || strstr(line, "NativeAdrenoMetal") || strstr(line, "libvulkan_freedreno") ||
            strstr(line, "/Library/Extensions/")) {
            if (++matches <= 32) fprintf(stderr, "METAL-PROBE lookup %s", line);
        }
    }
    free(line);
    int status = pclose(trace);
    fprintf(stderr, "METAL-PROBE fs_usage pid=%d matches=%u wait_status=%d\n", pid, matches, status);
}

int main(int argc, char **argv)
{
    @autoreleasepool {
        if (argc == 1) {
            fprintf(stderr, "METAL-PROBE start uid=%u\n", geteuid());
            pid_t framework = spawnPhase(argv[0], "framework");
            pid_t bundle = spawnPhase(argv[0], "bundle");
            if (framework > 0) traceFramework(framework);
            for (int i = 0; i < 2; ++i) {
                pid_t child = i ? bundle : framework;
                int status;
                if (child > 0 && waitpid(child, &status, 0) == child)
                    fprintf(stderr, "METAL-PROBE %s exit=%d signal=%d\n", i ? "bundle" : "framework",
                            WIFEXITED(status) ? WEXITSTATUS(status) : -1, WIFSIGNALED(status) ? WTERMSIG(status) : 0);
            }
            return 0;
        }
        if (argc == 2 && (!strcmp(argv[1], "enumerate-ready") || !strcmp(argv[1], "system-enumerate"))) {
            @try { enumerate(!strcmp(argv[1], "system-enumerate") ? "system" : "rc"); }
            @catch (NSException *e) { fprintf(stderr, "METAL-PROBE framework exception=%s\n", text(e.description)); return 1; }
            return 0;
        }
        if (argc != 2 || (strcmp(argv[1], "framework") && strcmp(argv[1], "bundle") && strcmp(argv[1], "system"))) return 2;
        io_service_t service = accelerator(argv[1]);
        if (!service) return 1;
        @try {
            BOOL system = !strcmp(argv[1], "system");
            if (system) {
                checkDiscovery(service, "system");
                validateInstalledBundle();
            }
            if (system || !strcmp(argv[1], "framework")) {
                // Start Metal in a fresh address space after service publication. fs_usage follows the same PID.
                fprintf(stderr, "METAL-PROBE framework accelerator published, starting clean enumeration\n");
                execl(argv[0], argv[0], system ? "system-enumerate" : "enumerate-ready", (char *)NULL);
                perror("METAL-PROBE exec framework");
                IOObjectRelease(service);
                return 1;
            }
            reportRegistry(service);
            checkDiscovery(service, "rc");
            inspect(service);
        } @catch (NSException *e) {
            fprintf(stderr, "METAL-PROBE %s exception=%s\n", argv[1], text(e.description));
            IOObjectRelease(service);
            return 1;
        }
        IOObjectRelease(service);
        return 0;
    }
}
