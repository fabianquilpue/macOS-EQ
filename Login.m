#import <Foundation/Foundation.h>
#import <ServiceManagement/ServiceManagement.h>
#include <unistd.h>

int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc == 2 && !strncmp(argv[1], "--", 2)) {
            SMAppService *service = SMAppService.mainAppService;
            NSError *error = nil;
            if (!strcmp(argv[1], "--enable")) {
                if (service.status != SMAppServiceStatusEnabled)
                    [service registerAndReturnError:&error];
            } else if (!strcmp(argv[1], "--disable")) {
                if (service.status != SMAppServiceStatusNotRegistered)
                    [service unregisterAndReturnError:&error];
            } else if (strcmp(argv[1], "--status")) {
                return 2;
            }
            if (error) {
                fprintf(stderr, "%s\n", error.description.UTF8String);
                return 1;
            }
            printf("%ld\n", (long)service.status);
            return 0;
        }
        NSString *path = [NSHomeDirectory() stringByAppendingPathComponent:@".local/bin/eq"];
        execl(path.fileSystemRepresentation, "eq", "--watch", NULL);
        perror("macOS EQ Login");
        return 1;
    }
}
