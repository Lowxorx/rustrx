// SPDX-License-Identifier: GPL-3.0-or-later
//! Trust in other people: a warning in the open room when someone's
//! identity (cross-signing master key) changes, what the room's members'
//! devices are like, and a person's devices for their page.
//! (part of `impl Core`; verifying itself is verification.rs)

use super::*;
use matrix_sdk_base::crypto::{IdentityState, IdentityStatusChange};
use std::collections::BTreeMap;

/// A warning's kind as the UI reads it; none for a state that needs none.
pub(crate) fn warning_name(state: &IdentityState) -> Option<&'static str> {
    match state {
        // their identity changed since it was first seen here
        IdentityState::PinViolation => Some("pin_violation"),
        // it changed after we had verified it: the serious one
        IdentityState::VerificationViolation => Some("verification_violation"),
        IdentityState::Pinned | IdentityState::Verified => None,
    }
}

/// The room's warnings after one batch of the SDK's stream: a person in a
/// violation is added (or changes kind), anyone else is taken out. The
/// stream only names who changed, so the whole set is kept here.
pub(crate) fn apply_changes(warnings: &mut BTreeMap<OwnedUserId, &'static str>, changes: &[IdentityStatusChange]) {
    for change in changes {
        match warning_name(&change.changed_to) {
            Some(kind) => {
                warnings.insert(change.user_id.clone(), kind);
            }
            None => {
                warnings.remove(&change.user_id);
            }
        }
    }
}

/// How a member's devices stand, for the room's state: "unsigned" when
/// one of them is not verified by its own owner (the red mark on messages,
/// someone could be listening in), "verified" when we verified the person
/// and so trust all their signed devices, else "signed" (the person
/// vouches for each device, we have not checked the person).
pub(crate) fn member_trust(person_verified: bool, devices_signed: &[bool]) -> &'static str {
    if devices_signed.iter().any(|s| !s) {
        "unsigned"
    } else if person_verified {
        "verified"
    } else {
        "signed"
    }
}

/// The room's state from its members' (`member_trust`): "unsigned" when
/// anyone has a device their owner did not verify, "verified" when every
/// other member is verified, "" otherwise (nothing to say).
pub(crate) fn room_trust_of(members: &[&str]) -> &'static str {
    if members.iter().any(|m| *m == "unsigned") {
        "unsigned"
    } else if !members.is_empty() && members.iter().all(|m| *m == "verified") {
        "verified"
    } else {
        ""
    }
}

/// Removes the room's warnings when its watch ends (aborted with the
/// room's page, or the stream gone).
struct WarningsGone<'a> {
    core: &'a Core,
    room_id: OwnedRoomId,
}

impl Drop for WarningsGone<'_> {
    fn drop(&mut self) {
        if let Ok(mut all) = self.core.identity_warnings.lock() {
            all.remove(&self.room_id);
        }
    }
}

impl Core {
    /// The open room's identity warnings, while its page is open: every
    /// change goes out as the full list ("identity_warnings", empty when
    /// all are gone). Never ends on its own: it is one arm of the room's
    /// task, and a room without encryption or a failed subscription must
    /// not end the timeline.
    pub(crate) async fn watch_identities(&self, room: Room) {
        let room_id = room.room_id().to_owned();
        if !room.encryption_state().is_encrypted() {
            return std::future::pending().await;
        }
        let mut stream = match room.subscribe_to_identity_status_changes().await {
            Ok(s) => Box::pin(s),
            Err(e) => {
                tracing::info!("identity warnings: not watched: {e}");
                return std::future::pending().await;
            }
        };
        let _gone = WarningsGone { core: self, room_id: room_id.clone() };
        // nobody in a violation yields nothing at first: an empty list, so a
        // page kept from an earlier open of the room shows no old warning
        self.emit(json!({"ev": "identity_warnings", "room_id": room_id.as_str(), "warnings": []}));
        while let Some(changes) = stream.next().await {
            // applied to the shared set, which the person's page reads and
            // identity_pin and identity_withdraw clear at once
            let warnings = match self.identity_warnings.lock() {
                Ok(mut all) => {
                    let set = all.entry(room_id.clone()).or_default();
                    apply_changes(set, &changes);
                    set.clone()
                }
                Err(_) => continue,
            };
            let mut list = Vec::new();
            for (user, kind) in &warnings {
                list.push(json!({"user_id": user.as_str(), "name": member_name(&room, user).await, "state": kind}));
            }
            tracing::info!(warnings = list.len(), "identity warnings");
            self.emit(json!({"ev": "identity_warnings", "room_id": room_id.as_str(), "warnings": list}));
        }
        std::future::pending().await
    }

    /// The warning about this person in a room whose page is open, if any.
    pub(crate) fn identity_warning(&self, room_id: &RoomId, user: &UserId) -> Option<&'static str> {
        self.identity_warnings.lock().ok()?.get(room_id)?.get(user).copied()
    }

    /// The person's warning gone from every open room's set, and each such
    /// room's list sent again: the page and the banner show it at once,
    /// without waiting for the SDK's stream.
    async fn forget_warning(&self, client: &Client, user: &UserId) {
        let changed: Vec<(OwnedRoomId, BTreeMap<OwnedUserId, &'static str>)> = match self.identity_warnings.lock() {
            Ok(mut all) => all
                .iter_mut()
                .filter_map(|(room, set)| set.remove(user).map(|_| (room.clone(), set.clone())))
                .collect(),
            Err(_) => return,
        };
        for (room_id, set) in changed {
            let Some(room) = client.get_room(&room_id) else { continue };
            let mut list = Vec::new();
            for (u, kind) in &set {
                list.push(json!({"user_id": u.as_str(), "name": member_name(&room, u).await, "state": kind}));
            }
            self.emit(json!({"ev": "identity_warnings", "room_id": room_id.as_str(), "warnings": list}));
        }
    }

    /// The person's changed identity accepted as theirs ("pin_violation"
    /// gone); the room's warning goes through the SDK's stream.
    pub(crate) async fn identity_pin(&self, user_id: &str, room_id: Option<&str>) -> Result<()> {
        let client = self.client().await?;
        let user = UserId::parse(user_id.trim())?;
        let identity = client.encryption().get_user_identity(&user).await?.context("no identity known for them")?;
        identity.pin().await?;
        self.forget_warning(&client, &user).await;
        self.user_info(user_id, room_id).await
    }

    /// Our earlier verification of a person taken back, after their
    /// identity changed ("verification_violation" gone); they are then
    /// unverified, as anyone we never verified.
    pub(crate) async fn identity_withdraw(&self, user_id: &str, room_id: Option<&str>) -> Result<()> {
        let client = self.client().await?;
        let user = UserId::parse(user_id.trim())?;
        let identity = client.encryption().get_user_identity(&user).await?.context("no identity known for them")?;
        identity.withdraw_verification().await?;
        self.forget_warning(&client, &user).await;
        self.user_info(user_id, room_id).await
    }

    /// A person's devices for their page, from the crypto store: each with
    /// its trust, "verified" (by us, through the person), "signed" (by its
    /// owner only) or "unsigned"; and the member's trust (`member_trust`).
    /// The names are the owner's own choice: the page shows the device ID
    /// beside each.
    pub(crate) async fn user_devices(&self, client: &Client, user: &UserId) -> (Vec<Value>, &'static str) {
        let verified = client.encryption().get_user_identity(user).await.ok().flatten().is_some_and(|i| i.is_verified());
        let Ok(devices) = client.encryption().get_user_devices(user).await else { return (Vec::new(), "") };
        let mut list = Vec::new();
        let mut signed = Vec::new();
        for d in devices.devices().filter(|d| !d.is_deleted()) {
            let trust = if d.is_verified() { "verified" } else if d.is_cross_signed_by_owner() { "signed" } else { "unsigned" };
            signed.push(d.is_cross_signed_by_owner());
            list.push(json!({"device_id": d.device_id().as_str(), "name": d.display_name(), "trust": trust}));
        }
        // a stable order: by name, then ID
        list.sort_by(|a, b| {
            let key = |v: &Value| (v["name"].as_str().unwrap_or("").to_lowercase(), v["device_id"].as_str().unwrap_or("").to_owned());
            key(a).cmp(&key(b))
        });
        (list, member_trust(verified, &signed))
    }

    /// The room's state of its other members' devices ("room_trust"):
    /// state "unsigned", "verified" or "" (`room_trust_of`), and how many
    /// members have an unsigned device. Only for an encrypted room, and not
    /// for one with more members than ROOM_TRUST_MAX_MEMBERS (state "").
    pub(crate) async fn room_trust(&self, room_id: &str) -> Result<()> {
        let room = self.room(room_id).await?;
        let client = self.client().await?;
        let own = client.user_id().context("no user id")?.to_owned();
        let mut ev = json!({"ev": "room_trust", "room_id": room.room_id().as_str(), "state": "", "unsigned_members": 0});
        if room.encryption_state().is_encrypted() {
            let members = room.members(RoomMemberships::JOIN).await?;
            if members.len() <= ROOM_TRUST_MAX_MEMBERS {
                let mut each = Vec::new();
                for m in members.iter().filter(|m| m.user_id() != &*own) {
                    each.push(self.user_devices(&client, m.user_id()).await.1);
                }
                ev["state"] = json!(room_trust_of(&each));
                ev["unsigned_members"] = json!(each.iter().filter(|m| **m == "unsigned").count());
            }
        }
        self.emit(ev);
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn change(user: &str, to: IdentityState) -> IdentityStatusChange {
        IdentityStatusChange { user_id: OwnedUserId::try_from(user).unwrap(), changed_to: to }
    }

    /// The kept set follows the stream's deltas: a violation is added, a
    /// pinned or verified state takes the person out, a later batch that
    /// names someone else leaves the first in.
    /// Planted-bug: make `warning_name` return None for
    /// VerificationViolation (a verified person's reset shows no warning).
    #[test]
    fn warnings_follow_the_stream() {
        let mut w = BTreeMap::new();
        apply_changes(&mut w, &[change("@a:x", IdentityState::PinViolation), change("@b:x", IdentityState::VerificationViolation)]);
        assert_eq!(w.get(&OwnedUserId::try_from("@a:x").unwrap()), Some(&"pin_violation"));
        assert_eq!(w.get(&OwnedUserId::try_from("@b:x").unwrap()), Some(&"verification_violation"));
        apply_changes(&mut w, &[change("@a:x", IdentityState::Pinned)]);
        assert_eq!(w.len(), 1);
        assert!(w.contains_key(&OwnedUserId::try_from("@b:x").unwrap()));
        apply_changes(&mut w, &[change("@b:x", IdentityState::Verified)]);
        assert!(w.is_empty());
    }

    /// One device its owner did not verify makes the member, and the room,
    /// "unsigned"; a room is "verified" only when every other member is.
    /// Planted-bug: `any` for `all` in room_trust_of's verified branch.
    #[test]
    fn room_trust_from_members() {
        assert_eq!(member_trust(true, &[true, false]), "unsigned");
        assert_eq!(member_trust(false, &[true, true]), "signed");
        assert_eq!(member_trust(true, &[true]), "verified");
        assert_eq!(member_trust(true, &[]), "verified");
        assert_eq!(room_trust_of(&["verified", "signed"]), "");
        assert_eq!(room_trust_of(&["verified", "unsigned"]), "unsigned");
        assert_eq!(room_trust_of(&["verified", "verified"]), "verified");
        assert_eq!(room_trust_of(&[]), "");
    }
}
