#pragma once

#import <UIKit/UIKit.h>

// The list of the game's cheats, over the right part of the screen. The game goes on behind it,
// and its own messages above the radar stay in view.
@interface GameCheatsPanel : UIView
- (instancetype)initWithClose:(void (^)(void))close;
- (void)refresh;  // shows what became of the last cheat
@end
