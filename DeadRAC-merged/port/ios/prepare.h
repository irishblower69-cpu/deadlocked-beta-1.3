// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
#import <Foundation/Foundation.h>

bool deadrac_prepare_disc(
    NSURL* data, NSDictionary* engine, void (^progress)(NSString*), NSError** error
);
void deadrac_reset_import_cancel();
void deadrac_cancel_import();
bool deadrac_import_cancelled();
