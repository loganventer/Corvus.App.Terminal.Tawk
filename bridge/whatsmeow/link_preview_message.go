package main

import (
	"go.mau.fi/whatsmeow/proto/waE2E"
	"google.golang.org/protobuf/proto"

	"tawk/bridge/whatsmeow/linkpreview"
)

// attachPreview puts the preview on a text message, the way a phone does: the
// link it is for, its title and description, and its thumbnail.
func attachPreview(ext *waE2E.ExtendedTextMessage, p *linkpreview.Preview) {
	ext.MatchedText = proto.String(p.URL)
	ext.Title = proto.String(p.Title)
	ext.Description = proto.String(p.Description)
	if len(p.Thumb) > 0 {
		ext.JPEGThumbnail = p.Thumb
	}
	ext.PreviewType = waE2E.ExtendedTextMessage_NONE.Enum()
}
