#import "PetPack.h"

static NSDictionary *readV1(NSURL *url) {
    NSData *data = [NSData dataWithContentsOfURL:url];
    if (!data) return nil;
    id value = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    if (![value isKindOfClass:NSDictionary.class] || ![value[@"formatVersion"] isEqual:@1] ||
        ![value[@"actions"] isKindOfClass:NSArray.class]) return nil;
    return value;
}
static BOOL matches(NSString *value, NSString *pattern) {
    return [value isKindOfClass:NSString.class] &&
           [value rangeOfString:pattern options:NSRegularExpressionSearch].location != NSNotFound;
}
static BOOL integer(NSNumber *value, NSInteger lo, NSInteger hi) {
    return [value isKindOfClass:NSNumber.class] && value.doubleValue == value.integerValue &&
           value.integerValue >= lo && value.integerValue <= hi;
}

NSDictionary *PetReadPack(NSURL *manifest, NSURL *extension) {
    NSMutableDictionary *pack = [readV1(manifest) mutableCopy];
    NSString *owner = pack[@"petId"];
    NSString *token = @"^[a-z0-9][a-z0-9_-]*$";
    if (!matches(owner, token) ||
        !matches(pack[@"atlas"], @"^([a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+[.]png$") ||
        !integer(pack[@"columns"], 1, 128) || !integer(pack[@"points"], 1, 2048) ||
        !integer(pack[@"pixels"], 1, 4096) || ![pack[@"interaction"] isKindOfClass:NSString.class]) return nil;
    NSInteger n = [pack[@"columns"] integerValue];
    NSArray *all = pack[@"actions"];
    if (extension) {
        NSDictionary *extra = readV1(extension);
        if (!extra) return nil;
        all = [all arrayByAddingObjectsFromArray:extra[@"actions"]];
    }
    NSMutableArray *accepted = [NSMutableArray array];
    NSMutableSet *keys = [NSMutableSet set];
    for (NSDictionary *action in all) {
        if (![action isKindOfClass:NSDictionary.class] || !matches(action[@"id"], token)) return nil;
        NSString *key = action[@"id"];
        if ([action[@"scope"] isEqual:@"pet"]) {
            if (!matches(action[@"petId"], token)) return nil;
            if (![owner isEqual:action[@"petId"]]) continue;
            key = [NSString stringWithFormat:@"%@/%@", owner, key];
        } else if (![action[@"scope"] isEqual:@"common"] || action[@"petId"]) return nil;
        if ([keys containsObject:key] || ![action[@"title"] isKindOfClass:NSString.class] ||
            ![action[@"title"] length]) return nil;
        NSArray *frames = action[@"frames"];
        if (![frames isKindOfClass:NSArray.class] || !frames.count ||
            !integer(action[@"fps"], frames.count == 1 ? 0 : 1, 120)) return nil;
        for (NSNumber *tile in frames) if (!integer(tile, 0, n * n - 1)) return nil;
        NSMutableDictionary *row = [action mutableCopy];
        row[@"key"] = key;
        [accepted addObject:row];
        [keys addObject:key];
    }
    if (![keys containsObject:@"idle"]) return nil;
    pack[@"actions"] = accepted;
    return pack;
}

NSInteger PetResolve(NSDictionary *pack, NSString *requested) {
    NSArray *keys = [pack[@"actions"] valueForKey:@"key"];
    NSUInteger i = [keys indexOfObject:requested ?: @""];
    return i == NSNotFound ? [keys indexOfObject:@"idle"] : i;
}
