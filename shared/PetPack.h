#import <Foundation/Foundation.h>

// Returns a validated manifest and adds a canonical key to each allowed action.
NSDictionary *PetReadPack(NSURL *manifest, NSURL *extension);
NSInteger PetResolve(NSDictionary *pack, NSString *requested);
