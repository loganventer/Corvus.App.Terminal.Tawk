package linkpreview

import (
	"html"
	"regexp"
	"strings"
)

var (
	ogTag      = regexp.MustCompile(`(?is)<meta\s[^>]*>`)
	ogProperty = regexp.MustCompile(`(?is)(?:property|name)\s*=\s*["']([^"']+)["']`)
	ogContent  = regexp.MustCompile(`(?is)content\s*=\s*["']([^"']*)["']`)
	titleTag   = regexp.MustCompile(`(?is)<title[^>]*>(.*?)</title>`)
	linkTag    = regexp.MustCompile(`(?is)<link\s[^>]*>`)
	linkRel    = regexp.MustCompile(`(?is)rel\s*=\s*["']([^"']+)["']`)
	linkHref   = regexp.MustCompile(`(?is)href\s*=\s*["']([^"']+)["']`)
)

// imageProperties are the meta tags a page names its picture in, best first.
var imageProperties = []string{"og:image:secure_url", "og:image", "og:image:url", "twitter:image", "twitter:image:src"}

// iconRels are the link relations a page names its icon in, best first.
var iconRels = []string{"apple-touch-icon", "apple-touch-icon-precomposed", "icon", "shortcut icon"}

// parsePage reads the title, description and the pictures a page
// offers (its preview images first, then its icons), with the page title and
// description meta as fallbacks.
func parsePage(page string) (title, desc string, images []string) {
	values := map[string]string{}
	for _, tag := range ogTag.FindAllString(page, 200) {
		p := ogProperty.FindStringSubmatch(tag)
		c := ogContent.FindStringSubmatch(tag)
		if p != nil && c != nil {
			key := strings.ToLower(p[1])
			if _, seen := values[key]; !seen {
				values[key] = html.UnescapeString(strings.TrimSpace(c[1]))
			}
		}
	}
	title = values["og:title"]
	if title == "" {
		title = values["twitter:title"]
	}
	if title == "" {
		if m := titleTag.FindStringSubmatch(page); m != nil {
			title = html.UnescapeString(strings.TrimSpace(m[1]))
		}
	}
	desc = values["og:description"]
	if desc == "" {
		desc = values["description"]
	}
	for _, key := range imageProperties {
		if v := values[key]; v != "" {
			images = append(images, v)
		}
	}
	images = append(images, pageIcons(page)...)
	return clip(title, 200), clip(desc, 400), images
}

// pageIcons lists the icons a page links to, in the order of iconRels.
func pageIcons(page string) []string {
	byRel := map[string]string{}
	for _, tag := range linkTag.FindAllString(page, 200) {
		r := linkRel.FindStringSubmatch(tag)
		h := linkHref.FindStringSubmatch(tag)
		if r != nil && h != nil {
			rel := strings.ToLower(strings.Join(strings.Fields(r[1]), " "))
			if _, seen := byRel[rel]; !seen {
				byRel[rel] = html.UnescapeString(strings.TrimSpace(h[1]))
			}
		}
	}
	var icons []string
	for _, rel := range iconRels {
		if v := byRel[rel]; v != "" {
			icons = append(icons, v)
		}
	}
	return icons
}

func clip(s string, n int) string {
	s = strings.Join(strings.Fields(s), " ")
	if r := []rune(s); len(r) > n {
		return string(r[:n])
	}
	return s
}
