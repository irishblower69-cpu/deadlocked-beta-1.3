// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
#import <UIKit/UIKit.h>

UIView* deadrac_launcher_view(
    UIViewController* owner,
    NSURL* data,
    void (^play)(),
    void (^importDisc)(NSURL*, void (^)(NSString*), void (^)(BOOL, NSString*))
);

NSDictionary* deadrac_ios_bundle();
