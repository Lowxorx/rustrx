// SPDX-License-Identifier: GPL-3.0-or-later
//! Sending where one is (m.location, the sender's own place: m.self). The
//! UI reads the position (QtPositioning) and sends the numbers; the geo:
//! URI (RFC 5870) is made here, so nothing else reaches the event.

use super::*;
use matrix_sdk::ruma::events::location::AssetType;

/// The geo: URI of a place: six decimals (about 0.1 m), always with a
/// point; the accuracy in whole metres where there is one
pub(crate) fn geo_uri(latitude: f64, longitude: f64, accuracy: Option<f64>) -> Result<String> {
    if !latitude.is_finite() || !(-90.0..=90.0).contains(&latitude) {
        bail!("latitude out of range");
    }
    if !longitude.is_finite() || !(-180.0..=180.0).contains(&longitude) {
        bail!("longitude out of range");
    }
    let mut uri = format!("geo:{latitude:.6},{longitude:.6}");
    if let Some(u) = accuracy.filter(|u| u.is_finite() && *u > 0.0) {
        uri.push_str(&format!(";u={}", u.round().min(1.0e7) as u64));
    }
    Ok(uri)
}

/// The text clients without maps show, and the room list and notifications
/// of most: the one given, or "Location: " and the coordinates as the URI
/// has them. English, as other clients send theirs; Rustrx's own row shows
/// the URI's numbers.
pub(crate) fn location_body(body: &str, latitude: f64, longitude: f64) -> String {
    match body.trim() {
        "" => format!("Location: {latitude:.6}, {longitude:.6}"),
        b => b.to_owned(),
    }
}

impl Core {
    /// The place as a message (in the thread when thread_root is given);
    /// body is the text clients without maps show, location_body when empty.
    pub(crate) async fn send_location(
        &'static self,
        room_id: &str,
        latitude: f64,
        longitude: f64,
        accuracy: Option<f64>,
        body: &str,
        thread_root: Option<&str>,
    ) -> Result<()> {
        let uri = geo_uri(latitude, longitude, accuracy)?;
        let room = self.room(room_id).await?;
        let tl = self.timeline_target(&room, thread_root).await?;
        tl.send_location(location_body(body, latitude, longitude), uri, None, None, Some(AssetType::Self_), None).await?;
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Planted-bug: format with {} (1e-7 becomes "1e-7", a comma-less
    /// exponent no geo: reader takes), or let 91 degrees through.
    #[test]
    fn geo_uri_form_and_ranges() {
        assert_eq!(geo_uri(52.520008, 13.404954, Some(12.4)).unwrap(), "geo:52.520008,13.404954;u=12");
        assert_eq!(geo_uri(-33.8688, 151.2093, None).unwrap(), "geo:-33.868800,151.209300");
        assert_eq!(geo_uri(0.0000001, -0.0000001, Some(0.0)).unwrap(), "geo:0.000000,-0.000000");
        assert_eq!(geo_uri(90.0, 180.0, Some(f64::NAN)).unwrap(), "geo:90.000000,180.000000");
        assert!(geo_uri(90.5, 0.0, None).is_err());
        assert!(geo_uri(0.0, -180.1, None).is_err());
        assert!(geo_uri(f64::NAN, 0.0, None).is_err());
        assert!(geo_uri(0.0, f64::INFINITY, None).is_err());
    }

    /// The body is words and the same numbers as the URI, never the URI
    /// itself (0.8.7 C2: the row and other clients showed "geo:...;u=25000").
    /// Planted-bug: send the URI as the body again.
    #[test]
    fn body_reads_as_words() {
        assert_eq!(location_body("", 51.1981, 6.68504), "Location: 51.198100, 6.685040");
        assert_eq!(location_body("  ", -33.8688, 151.2093), "Location: -33.868800, 151.209300");
        assert_eq!(location_body(" Home ", 1.0, 2.0), "Home");
    }
}
