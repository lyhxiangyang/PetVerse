#import "PetPack.h"

// Minimal command-line harness for the same package parser linked into both bundles.
int main(int argc, const char **argv) {
    @autoreleasepool {
        if (argc < 2) return 2;
        NSURL *url = [NSURL fileURLWithPath:@(argv[1])];
        NSURL *extra = argc > 2 ? [NSURL fileURLWithPath:@(argv[2])] : nil;
        NSDictionary *pack = PetReadPack(url, extra);
        if (!pack) return 1;
        NSMutableDictionary *requests = [NSMutableDictionary dictionary];
        for (int i = 3; i < argc; ++i) {
            NSString *key = @(argv[i]);
            requests[key] = pack[@"actions"][PetResolve(pack, key)][@"key"];
        }
        NSDictionary *proof = @{@"pack":pack, @"requests":requests};
        NSData *json = [NSJSONSerialization dataWithJSONObject:proof options:0 error:NULL];
        fwrite(json.bytes, 1, json.length, stdout);
        return 0;
    }
}
